#include <decatrack/core/render/SamplePreview.h>
#include <decatrack/core/mix/MixTargets.h>
#include <decatrack/core/voice/VoiceMath.h>

#include <algorithm>
#include <system_error>

namespace decatrack::render
{
    namespace
    {
        std::filesystem::file_time_type writeTime (const std::filesystem::path& file) noexcept
        {
            std::error_code error;
            const auto time = std::filesystem::last_write_time (file, error);
            return error ? std::filesystem::file_time_type {} : time;
        }
    }

    SamplePreview::SamplePreview (bool startThread)
    {
        if (startThread)
            loader = std::thread ([this] { loaderLoop(); });
    }

    SamplePreview::~SamplePreview()
    {
        {
            const std::scoped_lock lock (requestMutex);
            stopping = true;
        }

        requestCondition.notify_all();

        if (loader.joinable())
            loader.join();
    }

    void SamplePreview::prepare (double hostSampleRate) noexcept
    {
        hostRate = hostSampleRate > 0.0 ? hostSampleRate : 44100.0;
        head = {};
        fading = {};
        fadeLeft = 0;
        gainSet = false;
        sounding.store (false, std::memory_order_relaxed);
    }

    // ---- Thread message --------------------------------------------------------------------------

    void SamplePreview::load (const std::filesystem::path& file, bool playWhenReady)
    {
        {
            const std::scoped_lock lock (requestMutex);

            // Déjà chargé et inchangé : rejoué sans relire le disque.
            if (file == current.file && current.clip != nullptr && writeTime (file) == currentTime)
            {
                served = ++ticket;
                current.loading = false;

                if (playWhenReady)
                    publish (current.clip);

                changes.fetch_add (1, std::memory_order_release);
                return;
            }

            requested = file;
            playRequested = playWhenReady;
            ++ticket;
            current = { file, nullptr, {}, true };
            changes.fetch_add (1, std::memory_order_release);
        }

        requestCondition.notify_all();
    }

    void SamplePreview::replay()
    {
        const std::scoped_lock lock (requestMutex);

        if (current.clip != nullptr)
            publish (current.clip);
        else if (current.loading)
            playRequested = true;
    }

    void SamplePreview::stop()
    {
        const std::scoped_lock lock (requestMutex);
        playRequested = false;
        publish (nullptr);
    }

    SamplePreview::Status SamplePreview::status() const
    {
        const std::scoped_lock lock (requestMutex);
        return current;
    }

    void SamplePreview::setLevelDb (float db) noexcept
    {
        level.store (std::clamp (db, kMinLevelDb, kMaxLevelDb), std::memory_order_relaxed);
    }

    void SamplePreview::publish (std::shared_ptr<const PreviewClip> clip)
    {
        auto request = std::make_unique<Request>();
        request->previous = published;
        request->previousSerial = publishedSerial;
        request->serial = ++publishedSerial;
        request->clip = clip;
        published = std::move (clip);
        exchange.publish (std::move (request));
    }

    void SamplePreview::collectGarbage()
    {
        const std::scoped_lock lock (requestMutex);
        exchange.collectGarbage();
    }

    bool SamplePreview::service()
    {
        std::filesystem::path file;
        std::uint64_t wanted = 0;

        {
            const std::scoped_lock lock (requestMutex);

            if (served == ticket)
                return false;

            file = requested;
            wanted = ticket;
        }

        const auto time = writeTime (file);
        std::string error;
        auto clip = loadPreviewClip (file, kMaxSeconds, error); // hors verrou

        const std::scoped_lock lock (requestMutex);

        if (wanted != ticket)
            return true; // une autre demande est arrivée : au tour suivant

        served = wanted;
        current = { file, clip, error, false };
        currentTime = time;

        if (playRequested)
            publish (clip); // illisible : ce qui sonnait s'arrête

        changes.fetch_add (1, std::memory_order_release);
        return true;
    }

    void SamplePreview::loaderLoop()
    {
        for (;;)
        {
            {
                std::unique_lock lock (requestMutex);
                requestCondition.wait (lock, [this] { return stopping || served != ticket; });

                if (stopping)
                    return;
            }

            service();
        }
    }

    // ---- Thread audio ----------------------------------------------------------------------------

    // Ajoute une voix ; fadeFrom >= 0 : fondu de sortie, à partir de ce rang sur fadeLength. false : finie.
    bool SamplePreview::addVoice (const Voice& v, float* left, float* right, int numSamples,
                                  int fadeFrom, int fadeLength) const noexcept
    {
        const auto& clip = *v.clip;
        const auto frames = clip.numFrames();
        const double step = clip.sampleRate / hostRate;
        const double endFade = 1.0 / static_cast<double> (fadeLength);
        const float* sourceLeft = clip.audio.channel (0);
        const float* sourceRight = clip.audio.channel (clip.audio.numChannels() > 1 ? 1 : 0);
        auto ramp = gain; // chaque voix lit la même rampe de niveau

        for (int i = 0; i < numSamples; ++i)
        {
            const double position = static_cast<double> (v.frame + i) * step;
            const auto index = static_cast<std::int64_t> (position);

            if (index >= frames || (fadeFrom >= 0 && fadeFrom <= i))
                return false;

            const float t = static_cast<float> (position - static_cast<double> (index));
            const auto at = [frames] (const float* data, std::int64_t f) { return data[std::clamp<std::int64_t> (f, 0, frames - 1)]; };

            float g = ramp.next();
            const double remaining = (static_cast<double> (frames) - position) / step; // pas de clic à la fin
            g *= static_cast<float> (std::min (1.0, remaining * endFade));

            if (fadeFrom >= 0)
                g *= static_cast<float> (static_cast<double> (fadeFrom - i) * endFade);

            left[i] += g * voice::hermite (at (sourceLeft, index - 1), at (sourceLeft, index), at (sourceLeft, index + 1),
                                           at (sourceLeft, index + 2), t);
            right[i] += g * voice::hermite (at (sourceRight, index - 1), at (sourceRight, index), at (sourceRight, index + 1),
                                            at (sourceRight, index + 2), t);
        }

        return true;
    }

    void SamplePreview::render (const AudioBlockView& output) noexcept
    {
        const int fadeLength = std::max (1, static_cast<int> (hostRate * voice::kDeclickSeconds));
        const auto* request = exchange.acquireLatest();

        if (request != nullptr && request->serial != seenSerial)
        {
            // Les clips de la demande d'avant ne sont plus tenus que par celle-ci (previous).
            const bool follows = head.clip != nullptr && request->previousSerial == seenSerial;
            fading = follows ? Voice { request->previous.get(), head.frame } : Voice {};
            fadeLeft = follows ? fadeLength : 0;
            head = { request->clip.get(), 0 };
            seenSerial = request->serial;
        }

        const float target = mix::decibelsToGain (levelDb());

        if (! gainSet)
            gain.reset (target);
        else
            gain.setTarget (target, static_cast<int> (hostRate * 0.02));

        gainSet = true;

        const auto channel = [&output] (int bus, int side) -> float*
        {
            const int index = bus * kChannelsPerBus + side;
            return index < output.numChannels ? output.channel (index) : nullptr;
        };

        int bus = cue() ? kCueOutputBus : kMainOutputBus;

        if (channel (bus, 0) == nullptr)
            bus = kMainOutputBus;

        float* left = channel (bus, 0);
        float* right = channel (bus, 1);

        if (left != nullptr && right != nullptr)
        {
            if (fadeLeft > 0)
            {
                const bool more = addVoice (fading, left, right, output.numSamples, fadeLeft, fadeLength);
                fading.frame += output.numSamples;
                fadeLeft = more ? fadeLeft - output.numSamples : 0;

                if (fadeLeft <= 0)
                    fading = {};
            }

            if (head.clip != nullptr)
            {
                if (addVoice (head, left, right, output.numSamples, -1, fadeLength))
                    head.frame += output.numSamples;
                else
                    head = {};
            }
        }

        gain.skip (output.numSamples);
        sounding.store (head.clip != nullptr, std::memory_order_relaxed);
        shownPosition.store (head.clip == nullptr ? 0.0f
                                 : static_cast<float> (std::min (1.0, static_cast<double> (head.frame) * head.clip->sampleRate
                                                                          / hostRate / static_cast<double> (head.clip->numFrames()))),
                             std::memory_order_relaxed);
    }
}
