#include <decatrack/core/sample/SampleManager.h>
#include <decatrack/core/sample/SampleOverview.h>

#include <algorithm>

namespace decatrack::sample
{
    SampleManager::SampleManager (SampleManagerConfig managerConfig)
        : config (std::move (managerConfig)),
          sampleCache (config.cache != nullptr ? config.cache : SampleCache::shared())
    {
        for (int i = 0; i < std::max (config.numStreams, 0); ++i)
            streams.push_back (std::make_unique<StaticStream> (config.stream));

        // L'audio voit toujours un tableau (vide au départ).
        exchange.publishWithoutCollecting (std::make_unique<SampleSlotTable> (latest));

        if (config.startThreads)
        {
            loaderThread = std::thread ([this] { loaderLoop(); });
            streamerThread = std::thread ([this] { streamerLoop(); });
        }
    }

    SampleManager::~SampleManager()
    {
        {
            const std::scoped_lock lock (requestMutex, streamerMutex);
            stopping = true;
        }

        requestCondition.notify_all();
        streamerCondition.notify_all();

        if (loaderThread.joinable())
            loaderThread.join();

        if (streamerThread.joinable())
            streamerThread.join();

        // Le thread audio est arrêté : les membres (flux, tableaux, samples) sont détruits ici.
    }

    // ---------------------------------------------------------------- thread message

    bool SampleManager::loadFlex (int slot, const std::filesystem::path& file)
    {
        return ! file.empty() && enqueue (SlotKind::Flex, slot, file);
    }

    bool SampleManager::loadStatic (int slot, const std::filesystem::path& file)
    {
        return ! file.empty() && enqueue (SlotKind::Static, slot, file);
    }

    bool SampleManager::unload (SlotKind kind, int slot)
    {
        return enqueue (kind, slot, {});
    }

    bool SampleManager::enqueue (SlotKind kind, int slot, const std::filesystem::path& file)
    {
        if (! isValidSlot (kind, slot))
            return false;

        {
            const std::scoped_lock lock (requestMutex);
            const auto ticket = ++nextTicket;
            auto* tickets = kind == SlotKind::Flex ? latestFlexTicket.data() : latestStaticTicket.data();
            tickets[slot] = ticket;
            requests.push_back (Request { kind, slot, file, ticket });
        }

        if (! file.empty())
        {
            SlotStatus loading;
            loading.state = SlotState::Loading;
            loading.file = file;
            setStatus (kind, slot, loading);
        }

        requestCondition.notify_all();
        return true;
    }

    SlotState SampleManager::state (SlotKind kind, int slot) const
    {
        if (! isValidSlot (kind, slot))
            return SlotState::Empty;

        const std::scoped_lock lock (statusMutex);
        const auto* all = kind == SlotKind::Flex ? flexStatus.data() : staticStatus.data();
        return all[slot].state;
    }

    SlotStatus SampleManager::status (SlotKind kind, int slot) const
    {
        if (! isValidSlot (kind, slot))
            return {};

        const std::scoped_lock lock (statusMutex);
        const auto index = static_cast<std::size_t> (slot);
        return kind == SlotKind::Flex ? flexStatus[index] : staticStatus[index];
    }

    void SampleManager::setStatus (SlotKind kind, int slot, const SlotStatus& status)
    {
        {
            const std::scoped_lock lock (statusMutex);
            const auto index = static_cast<std::size_t> (slot);
            (kind == SlotKind::Flex ? flexStatus[index] : staticStatus[index]) = status;
        }

        version.fetch_add (1, std::memory_order_acq_rel);
    }

    bool SampleManager::waitUntilIdle (std::chrono::milliseconds timeout)
    {
        if (! config.startThreads)
        {
            while (serviceLoads()) {}
            return true;
        }

        std::unique_lock lock (requestMutex);
        return requestCondition.wait_for (lock, timeout, [this] { return requests.empty() && requestsInProgress == 0; });
    }

    // ---------------------------------------------------------------- thread de chargement

    bool SampleManager::isLatest (const Request& request) const
    {
        const auto* tickets = request.kind == SlotKind::Flex ? latestFlexTicket.data() : latestStaticTicket.data();
        return tickets[request.slot] == request.ticket;
    }

    bool SampleManager::serviceLoads()
    {
        Request request;

        {
            const std::scoped_lock lock (requestMutex);

            if (requests.empty())
                return false;

            request = std::move (requests.front());
            requests.pop_front();
            ++requestsInProgress;
        }

        process (request);

        {
            const std::scoped_lock lock (requestMutex);
            --requestsInProgress;
        }

        requestCondition.notify_all();
        return true;
    }

    void SampleManager::process (const Request& request)
    {
        {
            const std::scoped_lock lock (requestMutex);

            if (! isLatest (request))
                return; // remplacée par une demande plus récente pour le même slot
        }

        const auto index = static_cast<std::size_t> (request.slot);
        SlotStatus status;
        status.file = request.file;
        std::shared_ptr<const SampleData> flex;
        std::shared_ptr<const StaticSample> stat;

        if (! request.file.empty())
        {
            if (request.kind == SlotKind::Flex)
            {
                auto result = sampleCache->load (request.file);
                flex = std::move (result.sample);
                status.error = std::move (result.error);

                if (flex != nullptr)
                {
                    status.sampleRate = flex->sampleRate();
                    status.numChannels = flex->numChannels();
                    status.numFrames = flex->numFrames();
                    status.overview = computeOverview (flex->audio);
                }
            }
            else
            {
                stat = StaticSample::open (request.file, config.staticPreloadFrames, status.error);

                if (stat != nullptr)
                {
                    status.sampleRate = stat->sampleRate();
                    status.numChannels = stat->numChannels();
                    status.numFrames = stat->numFrames();
                    status.overview = computeFileOverview (request.file);
                }
            }

            status.state = (flex != nullptr || stat != nullptr) ? SlotState::Ready : SlotState::Failed;
        }

        {
            // Une demande arrivée pendant le décodage l'emporte : ce résultat est abandonné.
            const std::scoped_lock lock (requestMutex);

            if (! isLatest (request))
                return;
        }

        // Le slot contient toujours ce qu'annonce son état : après un échec, il est vide.
        if (request.kind == SlotKind::Flex)
            latest.flex[index] = std::move (flex);
        else
            latest.statics[index] = std::move (stat);

        exchange.publishWithoutCollecting (std::make_unique<SampleSlotTable> (latest));

        setStatus (request.kind, request.slot, status);
    }

    void SampleManager::loaderLoop()
    {
        for (;;)
        {
            {
                std::unique_lock lock (requestMutex);
                requestCondition.wait (lock, [this] { return stopping || ! requests.empty(); });

                if (stopping)
                    return;
            }

            serviceLoads();
        }
    }

    // ---------------------------------------------------------------- thread de streaming

    void SampleManager::serviceStreams()
    {
        // Avant de détruire un tableau rendu par l'audio, les flux prennent leur référence sur
        // les samples Static que l'audio leur a demandé de jouer (commandes antérieures au rendu).
        exchange.collectGarbage ([this]
        {
            for (auto& s : streams)
                s->takeCommands();
        });

        for (auto& s : streams)
        {
            s->takeCommands();
            s->fill (streamScratch);
        }
    }

    void SampleManager::streamerLoop()
    {
        for (;;)
        {
            serviceStreams();

            std::unique_lock lock (streamerMutex);

            if (streamerCondition.wait_for (lock, config.streamPollInterval, [this] { return stopping; }))
                return;
        }
    }
}
