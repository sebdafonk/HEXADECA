#include <decatrack/core/voice/TrackVoice.h>

namespace decatrack::voice
{
    void TrackVoice::prepare (double hostSampleRate, const std::array<sample::StaticStream*, kVoicesPerTrack>& streams)
    {
        for (std::size_t i = 0; i < voices.size(); ++i)
            voices[i].prepare (hostSampleRate, streams[i]);

        current = -1;
    }

    bool TrackVoice::trigger (const sample::SampleSlotTable& slots, SourceKind kind, int slot, const NoteParams& params) noexcept
    {
        for (auto& v : voices)
            v.fadeOut();

        // Une voix libre, sinon celle qui a le plus avancé dans son fondu (la plus ancienne).
        int chosen = -1;

        for (int i = 0; i < kVoicesPerTrack && chosen < 0; ++i)
            if (! voices[static_cast<std::size_t> (i)].isActive())
                chosen = i;

        if (chosen < 0)
        {
            chosen = 0;

            for (int i = 1; i < kVoicesPerTrack; ++i)
                if (voices[static_cast<std::size_t> (i)].samplesSinceStart() > voices[static_cast<std::size_t> (chosen)].samplesSinceStart())
                    chosen = i;
        }

        current = chosen;
        return voices[static_cast<std::size_t> (chosen)].start (slots, kind, slot, params);
    }

    void TrackVoice::render (const sample::SampleSlotTable& slots, float* left, float* right, int numSamples) noexcept
    {
        for (auto& v : voices)
            v.render (slots, left, right, numSamples);
    }

    const SampleVoice* TrackVoice::playingVoice() const noexcept
    {
        if (current < 0)
            return nullptr;

        const auto& v = voices[static_cast<std::size_t> (current)];
        return v.isActive() && ! v.isFadingOut() ? &v : nullptr;
    }

    void TrackVoice::applyLive (const LiveParams& params) noexcept
    {
        if (playingVoice() != nullptr)
            voices[static_cast<std::size_t> (current)].applyLive (params);
    }

    void TrackVoice::setModulation (const VoiceModulation& modulation, std::int64_t rampSamples) noexcept
    {
        if (playingVoice() != nullptr)
            voices[static_cast<std::size_t> (current)].setModulation (modulation, rampSamples);
    }

    void TrackVoice::setGate (std::int64_t samples) noexcept
    {
        if (playingVoice() != nullptr)
            voices[static_cast<std::size_t> (current)].setGate (samples);
    }

    void TrackVoice::release() noexcept
    {
        if (current >= 0)
            voices[static_cast<std::size_t> (current)].release();
    }

    void TrackVoice::stop() noexcept
    {
        for (auto& v : voices)
            v.stop();

        current = -1;
    }

    bool TrackVoice::isActive() const noexcept
    {
        for (const auto& v : voices)
            if (v.isActive())
                return true;

        return false;
    }
}
