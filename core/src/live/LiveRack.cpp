#include <decatrack/core/live/LiveRack.h>

#include <algorithm>
#include <cmath>

namespace decatrack::live
{
    void LiveRack::prepare (double sampleRate, int maxSegmentSamples)
    {
        const double rate = sampleRate > 0.0 ? sampleRate : 48000.0;
        capacity = std::max (maxSegmentSamples, 1);
        feed.assign (static_cast<std::size_t> (2 * capacity), 0.0f);
        loop.assign (static_cast<std::size_t> (2 * capacity), 0.0f);
        memory.setCapacity (std::max<std::int64_t> (1, static_cast<std::int64_t> (maxLoopSeconds * rate)));

        for (int t = 0; t < kNumTracks; ++t)
        {
            tracks[static_cast<std::size_t> (t)].prepare (rate);
            looper (t).setBuffer (memory.data (t), memory.capacity());
            looper (t).prepare (rate);
        }

        inputs.fill (nullptr);
        inputSamples = 0;
        masterTrack = -1;
    }

    bool LiveRack::pushCommand (int track, LooperCommand command) noexcept
    {
        if (track < 0 || track >= kNumTracks)
            return false;

        return commands.tryPush ({ static_cast<std::uint8_t> (track), command });
    }

    LooperStatus LiveRack::status (int track) const noexcept
    {
        const auto& p = published[static_cast<std::size_t> (track)];
        LooperStatus s;
        s.state = static_cast<LooperState> (p.state.load (std::memory_order_relaxed));
        s.armed = p.armed.load (std::memory_order_relaxed);
        s.synced = p.synced.load (std::memory_order_relaxed);
        s.frames = p.frames.load (std::memory_order_relaxed);
        s.position = p.position.load (std::memory_order_relaxed);
        s.quarters = p.quarters.load (std::memory_order_relaxed);
        s.backwards = p.backwards.load (std::memory_order_relaxed);
        return s;
    }

    bool LiveRack::copyLoop (int track, render::MultiChannelBuffer& out) const
    {
        if (track < 0 || track >= kNumTracks)
            return false;

        const auto s = status (track);
        const float* data = memory.data (track);
        const auto cap = memory.capacity();
        const auto frames = std::min<std::int64_t> (s.frames, cap);

        if (data == nullptr || frames <= 0 || s.state == LooperState::Empty || s.state == LooperState::Recording)
            return false;

        out.setSize (2, frames);
        std::copy (data, data + frames, out.channel (0));
        std::copy (data + cap, data + cap + frames, out.channel (1));
        return true;
    }

    int LiveRack::peaks (int track, float* out, int bins) const noexcept
    {
        if (track < 0 || track >= kNumTracks || bins <= 0)
            return 0;

        const float* data = memory.data (track);
        const auto cap = memory.capacity();
        const auto frames = std::min<std::int64_t> (status (track).frames, cap);

        if (data == nullptr || frames <= 0)
            return 0;

        constexpr std::int64_t kProbes = 48; // lectures par colonne : coût fixe, même pour une minute de boucle
        for (int b = 0; b < bins; ++b)
        {
            const auto from = frames * b / bins;
            const auto to = std::max (from + 1, frames * (b + 1) / bins);
            const auto stride = std::max<std::int64_t> (1, (to - from) / kProbes);
            float peak = 0.0f;

            for (auto f = from; f < to; f += stride)
                peak = std::max ({ peak, std::fabs (data[f]), std::fabs (data[cap + f]) });

            out[b] = std::min (peak, 1.0f);
        }

        return bins;
    }

    void LiveRack::setInput (const float* a, const float* b, const float* c, const float* d, int numSamples) noexcept
    {
        inputs = { a, b, c, d };
        const bool any = (a != nullptr && b != nullptr) || (c != nullptr && d != nullptr);
        inputSamples = any ? numSamples : 0;
    }

    void LiveRack::beginBlock (const LoopClock& clock, bool transportMoved, bool transportStopped) noexcept
    {
        for (int t = 0; t < kNumTracks; ++t)
        {
            looper (t).setBuffer (memory.data (t), memory.capacity());

            if (transportMoved)
                looper (t).transportMoved (clock);

            if (transportStopped)
            {
                looper (t).transportStopped (clock);
                track (t).release();
            }
        }
    }

    void LiveRack::takeCommands (const LoopClock& clock) noexcept
    {
        Request request;

        while (commands.tryPop (request))
        {
            const int track = request.track;

            // Plus aucune boucle en lecture : la prochaine enregistrée devient maître.
            if (request.command == LooperCommand::Record)
            {
                bool playing = false;

                for (const auto& l : loopers)
                    playing = playing || (! l.isEmpty() && l.status().state != LooperState::Stopped);

                if (! playing || (masterTrack >= 0 && looper (masterTrack).isEmpty()))
                    masterTrack = -1;

                looper (track).setMaster (masterTrack >= 0 && masterTrack != track ? looper (masterTrack).asMaster() : LoopMaster {});

                if (masterTrack < 0)
                    masterTrack = track;
            }

            looper (track).command (request.command, clock);
        }
    }

    void LiveRack::endBlock() noexcept
    {
        inputs.fill (nullptr);
        inputSamples = 0;

        for (int t = 0; t < kNumTracks; ++t)
        {
            const auto s = looper (t).status();
            auto& p = published[static_cast<std::size_t> (t)];
            p.state.store (static_cast<std::uint8_t> (s.state), std::memory_order_relaxed);
            p.armed.store (s.armed, std::memory_order_relaxed);
            p.synced.store (s.synced, std::memory_order_relaxed);
            p.frames.store (s.frames, std::memory_order_relaxed);
            p.position.store (s.position, std::memory_order_relaxed);
            p.quarters.store (s.quarters, std::memory_order_relaxed);
            p.backwards.store (s.backwards, std::memory_order_relaxed);
        }
    }

    void LiveRack::setMachine (int index, model::MachineType machine, bool continuous, bool snap) noexcept
    {
        auto source = LiveSource::None;

        if (machine == model::MachineType::Thru)
            source = LiveSource::Input;
        else if (machine == model::MachineType::Neighbor)
            source = LiveSource::Neighbor;
        else if (machine == model::MachineType::Pickup)
            source = LiveSource::Looper;

        // Seul Thru attend les trigs : Neighbor est un insert, Pickup joue sa boucle.
        track (index).configure (source, continuous || machine != model::MachineType::Thru, snap);
    }

    void LiveRack::runLooper (int index, const LoopClock& clock, int start, int numSamples) noexcept
    {
        auto& l = looper (index);
        const bool listening = track (index).uses (LiveSource::Looper);

        if (l.isIdle() && ! listening)
            return;

        auto at = clock;
        at.sample += start;
        const float* a = nullptr;
        const float* b = nullptr;
        input (model::inputPair (l.currentSettings().input), start, numSamples, a, b);
        l.process (at, a, b, loop.data(), loop.data() + capacity, numSamples);
    }

    void LiveRack::render (int index, int start, float* left, float* right, int numSamples) noexcept
    {
        auto& t = track (index);

        // En deux morceaux quand la porte se ferme au milieu pour changer de signal.
        for (int done = 0; done < numSamples;)
        {
            t.settle();
            const float* a = nullptr;
            const float* b = nullptr;
            const float* c = nullptr;
            const float* d = nullptr;

            if (t.source() == LiveSource::Input)
            {
                input (0, start, numSamples, a, b);
                input (1, start, numSamples, c, d);

                if (a != nullptr)
                {
                    a += done;
                    b += done;
                }

                if (c != nullptr)
                {
                    c += done;
                    d += done;
                }
            }
            else if (t.source() == LiveSource::Neighbor && index > 0)
            {
                a = feedLeft() + done;
                b = feedRight() + done;
            }
            else if (t.source() == LiveSource::Looper)
            {
                a = loop.data() + done; // l'entrée choisie est déjà prise par le looper
                b = loop.data() + capacity + done;
            }

            done += t.process (a, b, c, d, left + done, right + done, numSamples - done);
        }
    }

    void LiveRack::clearFeed (int numSamples) noexcept
    {
        std::fill (feedLeft(), feedLeft() + numSamples, 0.0f);
        std::fill (feedRight(), feedRight() + numSamples, 0.0f);
    }
}
