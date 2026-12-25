#include <decatrack/core/mix/Mixer.h>
#include <decatrack/core/voice/VoiceMath.h>

#include <algorithm>
#include <cmath>

namespace decatrack::mix
{
    namespace
    {
        void retarget (GainRamp& ramp, float target, int length, bool snap) noexcept
        {
            if (snap)
                ramp.reset (target);
            else
                ramp.setTarget (target, length);
        }
    }

    void Mixer::prepare (double sampleRate) noexcept
    {
        const double rate = sampleRate > 0.0 ? sampleRate : 48000.0;
        rampLength = static_cast<int> (std::max<std::int64_t> (1, voice::msToSamples (kMixRampSeconds * 1000.0, rate)));
        snapToTargets = true;

        for (auto& t : tracks)
            t.peakLeft = t.peakRight = 0.0f;
    }

    void Mixer::beginBlock (const model::Project& project, std::uint32_t activeTrackOutputs,
                            std::uint32_t chainedTracks) noexcept
    {
        setTargets (computeMixTargets (project, activeTrackOutputs, chainedTracks));
    }

    void Mixer::setTargets (const MixTargets& targets) noexcept
    {
        const bool snap = snapToTargets;
        snapToTargets = false;

        for (int i = 0; i < kNumTracks; ++i)
        {
            auto& state = tracks[static_cast<std::size_t> (i)];
            const auto& target = targets.tracks[static_cast<std::size_t> (i)];

            retarget (state.mainLeft, target.main.left, rampLength, snap);
            retarget (state.mainRight, target.main.right, rampLength, snap);
            retarget (state.separateLeft, target.separate.left, rampLength, snap);
            retarget (state.separateRight, target.separate.right, rampLength, snap);
            retarget (state.meterLeft, target.meter.left, rampLength, snap);
            retarget (state.meterRight, target.meter.right, rampLength, snap);
            retarget (state.feedLeft, target.feed.left, rampLength, snap);
            retarget (state.feedRight, target.feed.right, rampLength, snap);
            retarget (state.cueLeft, target.cue.left, rampLength, snap);
            retarget (state.cueRight, target.cue.right, rampLength, snap);
        }

        retarget (master, targets.master, rampLength, snap);
    }

    void Mixer::addTrack (int track, const float* left, const float* right, int numFrames,
                          const render::AudioBlockView& output, int offset,
                          float* feedLeft, float* feedRight) noexcept
    {
        auto& s = tracks[static_cast<std::size_t> (track)];
        const int mainChannel = kMainOutputBus * kChannelsPerBus;
        const int separateChannel = trackOutputBus (track) * kChannelsPerBus;
        const int cueChannel = kCueOutputBus * kChannelsPerBus;

        float* const mainL = channelOrNull (output, mainChannel);
        float* const mainR = channelOrNull (output, mainChannel + 1);
        float* const sepL = channelOrNull (output, separateChannel);
        float* const sepR = channelOrNull (output, separateChannel + 1);
        float* const cueL = channelOrNull (output, cueChannel);
        float* const cueR = channelOrNull (output, cueChannel + 1);
        const bool hasMain = mainL != nullptr && mainR != nullptr;
        const bool hasSeparate = sepL != nullptr && sepR != nullptr;
        const bool hasCue = cueL != nullptr && cueR != nullptr;

        float peakL = s.peakLeft;
        float peakR = s.peakRight;

        // Une seule boucle : hors rampe, next() rend la cible sans calcul (gain 1 : signal intact).
        for (int i = 0; i < numFrames; ++i)
        {
            const float l = left[i];
            const float r = right[i];
            const float gainMainL = s.mainLeft.next();
            const float gainMainR = s.mainRight.next();
            const float gainSepL = s.separateLeft.next();
            const float gainSepR = s.separateRight.next();
            const float gainCueL = s.cueLeft.next();
            const float gainCueR = s.cueRight.next();

            if (hasMain)
            {
                mainL[offset + i] += l * gainMainL;
                mainR[offset + i] += r * gainMainR;
            }

            if (hasSeparate)
            {
                sepL[offset + i] += l * gainSepL;
                sepR[offset + i] += r * gainSepR;
            }

            if (hasCue)
            {
                cueL[offset + i] += l * gainCueL;
                cueR[offset + i] += r * gainCueR;
            }

            peakL = std::max (peakL, std::fabs (l * s.meterLeft.next()));
            peakR = std::max (peakR, std::fabs (r * s.meterRight.next()));
        }

        s.peakLeft = peakL;
        s.peakRight = peakR;

        if (feedLeft != nullptr && feedRight != nullptr)
        {
            for (int i = 0; i < numFrames; ++i)
            {
                feedLeft[i] = left[i] * s.feedLeft.next();
                feedRight[i] = right[i] * s.feedRight.next();
            }
        }
        else
        {
            s.feedLeft.skip (numFrames);
            s.feedRight.skip (numFrames);
        }
    }

    void Mixer::skipTrack (int track, int numFrames) noexcept
    {
        auto& s = tracks[static_cast<std::size_t> (track)];
        s.mainLeft.skip (numFrames);
        s.mainRight.skip (numFrames);
        s.separateLeft.skip (numFrames);
        s.separateRight.skip (numFrames);
        s.meterLeft.skip (numFrames);
        s.meterRight.skip (numFrames);
        s.feedLeft.skip (numFrames);
        s.feedRight.skip (numFrames);
        s.cueLeft.skip (numFrames);
        s.cueRight.skip (numFrames);
    }

    void Mixer::endBlock (const render::AudioBlockView& output) noexcept
    {
        float* const mainL = channelOrNull (output, kMainOutputBus * kChannelsPerBus);
        float* const mainR = channelOrNull (output, kMainOutputBus * kChannelsPerBus + 1);
        float peakL = 0.0f;
        float peakR = 0.0f;

        if (mainL != nullptr && mainR != nullptr)
        {
            for (int i = 0; i < output.numSamples; ++i)
            {
                const float gain = master.next();
                mainL[i] *= gain;
                mainR[i] *= gain;
                peakL = std::max (peakL, std::fabs (mainL[i]));
                peakR = std::max (peakR, std::fabs (mainR[i]));
            }
        }
        else
        {
            master.skip (output.numSamples);
        }

        for (int t = 0; t < kNumTracks; ++t)
        {
            auto& s = tracks[static_cast<std::size_t> (t)];
            meterValues.publish (t, s.peakLeft, s.peakRight);
            s.peakLeft = s.peakRight = 0.0f;
        }

        meterValues.publish (MixerMeters::kMainMeter, peakL, peakR);
    }

    StereoGains Mixer::mainGain (int track) const noexcept
    {
        const auto& s = tracks[static_cast<std::size_t> (track)];
        return { s.mainLeft.current(), s.mainRight.current() };
    }

    StereoGains Mixer::cueGain (int track) const noexcept
    {
        const auto& s = tracks[static_cast<std::size_t> (track)];
        return { s.cueLeft.current(), s.cueRight.current() };
    }

    StereoGains Mixer::separateGain (int track) const noexcept
    {
        const auto& s = tracks[static_cast<std::size_t> (track)];
        return { s.separateLeft.current(), s.separateRight.current() };
    }
}
