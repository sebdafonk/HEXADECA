#include <decatrack/core/mix/MixTargets.h>
#include <decatrack/core/voice/VoiceMath.h>

namespace decatrack::mix
{
    namespace
    {
        // 1 dB = 12 / (20 log10 2) demi-tons de rapport d'amplitude.
        constexpr double kLog2Of10 = 3.321928094887362;
        constexpr double kSemitonesPerDecibel = 12.0 * kLog2Of10 / 20.0;

        StereoGains scaled (StereoGains gains, float factor) noexcept
        {
            return { gains.left * factor, gains.right * factor };
        }
    }

    float decibelsToGain (float db) noexcept
    {
        if (! (db > model::kMixLevelMinDb)) // attrape aussi NaN
            return 0.0f;

        if (db > model::kMixLevelMaxDb)
            db = model::kMixLevelMaxDb;

        return static_cast<float> (voice::semitoneRatio (static_cast<double> (db) * kSemitonesPerDecibel));
    }

    StereoGains balanceGains (float balance) noexcept
    {
        const float b = model::clampBalance (balance);
        return { b > 0.0f ? 1.0f - b : 1.0f, b < 0.0f ? 1.0f + b : 1.0f };
    }

    Routes resolveRouting (model::TrackRouting routing, bool outputActiveInHost) noexcept
    {
        switch (routing)
        {
            case model::TrackRouting::Main:     return { true, false };
            case model::TrackRouting::Separate: return { false, true };
            case model::TrackRouting::Both:     return { true, true };
            case model::TrackRouting::Auto:
            default:                            return { ! outputActiveInHost, true };
        }
    }

    MixTargets computeMixTargets (const model::Project& project, std::uint32_t activeTrackOutputs,
                                  std::uint32_t chainedTracks) noexcept
    {
        MixTargets targets;
        targets.master = decibelsToGain (project.masterLevelDb);
        const float cueGain = decibelsToGain (project.cueLevelDb);

        bool anySolo = false;

        for (int t = 0; t < kNumTracks; ++t)
            anySolo = anySolo || (! project.isMaster (t) && project.trackMix (t).solo);

        bool chainSolo = false; // solo d'une piste de la chaîne qui arrive à la piste t

        for (int t = 0; t < kNumTracks; ++t)
        {
            const auto& mix = project.trackMix (t);
            auto& out = targets.tracks[static_cast<std::size_t> (t)];

            const bool takesPrevious = t > 0 && (chainedTracks & trackOutputBit (t)) != 0;
            const bool feedsNext = t + 1 < kNumTracks && (chainedTracks & trackOutputBit (t + 1)) != 0;
            chainSolo = mix.solo || (takesPrevious && chainSolo);

            const bool soloed = feedsNext ? mix.solo : chainSolo;
            // La piste master porte le mix : un solo ne la coupe pas, et elle reste dans le mix.
            const bool master = project.isMaster (t);
            const bool audible = ! mix.mute && (master || ! anySolo || soloed);
            const float audibleGain = audible ? 1.0f : 0.0f;
            const StereoGains levels = scaled (balanceGains (mix.balance), decibelsToGain (mix.levelDb));
            const auto routes = resolveRouting (mix.routing, (activeTrackOutputs & trackOutputBit (t)) != 0);
            const StereoGains fader = scaled (levels, audibleGain);

            if (feedsNext)
                out.feed = scaled (levels, mix.mute ? 0.0f : 1.0f);

            if (mix.cue)
                out.cue = project.cuePostFader ? scaled (fader, cueGain) : StereoGains { cueGain, cueGain };

            out.meter = feedsNext ? out.feed : fader;
            out.main = (routes.main || master) && ! feedsNext ? fader : StereoGains { 0.0f, 0.0f };

            if (! routes.separate)
                out.separate = { 0.0f, 0.0f };
            else if (mix.tap == model::SeparateTap::PreFader)
                out.separate = { audibleGain, audibleGain };
            else
                out.separate = fader;
        }

        return targets;
    }
}
