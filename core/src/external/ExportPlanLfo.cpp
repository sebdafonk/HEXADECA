#include "ExportUsage.h"
#include "ImportFxKnobs.h"
#include "ImportTone.h"

#include <decatrack/core/fx/FxKnobs.h>

// Destinations des LFO d'une piste audio (ExportPlan.cpp).
namespace decatrack::external
{
    namespace
    {
        using model::ParamId;

        // PMTR d'une destination : sa position dans les 32 octets d'un pas ; -1 : pas d'équivalent.
        int targetOf (const TrackPlan& plan, const model::TrackSound& sound, mod::LfoDest dest) noexcept
        {
            using mod::LfoDest;
            const auto fxByte = [] (int slot, int knob) { return static_cast<int> (kLockFx) + 6 * slot + knob; };

            switch (dest)
            {
                case LfoDest::Pitch:  return kLockPitch;
                case LfoDest::Volume: return kLockAmp + kAmpVolume;
                case LfoDest::Pan:    return kLockBalance;
                case LfoDest::Start:  return plan.slice ? -1 : static_cast<int> (kLockStart);
                case LfoDest::Length: return kLockLength;
                case LfoDest::Rate:   return kLockRate;
                default: break;
            }

            if (dest == LfoDest::FilterFreq || dest == LfoDest::FilterReso || dest == LfoDest::FilterEnv)
            {
                const int s = plan.slotOf (FxSource::Filter);
                const int type = static_cast<int> (sound.param (ParamId::FilterType) + 0.5f);
                const bool high = type == static_cast<int> (fx::FilterType::HighPass) || type == static_cast<int> (fx::FilterType::BandPass);
                const int knob = dest == LfoDest::FilterFreq ? (high ? 0 : 1) : (dest == LfoDest::FilterReso ? 2 : 3);
                return s < 0 ? -1 : fxByte (s, knob);
            }

            if (dest == LfoDest::EqLowGain || dest == LfoDest::EqMidGain || dest == LfoDest::EqHighGain)
            {
                const int s = plan.slotOf (FxSource::Eq);
                const int band = static_cast<int> (dest) - static_cast<int> (LfoDest::EqLowGain);

                for (int i = 0; i < 2; ++i)
                    if (s >= 0 && plan.eqBands[static_cast<std::size_t> (i)] == band)
                        return fxByte (s, 3 * i + 1);

                return -1;
            }

            const int knob = static_cast<int> (dest) - static_cast<int> (LfoDest::Fx1A);

            if (knob < 0 || knob >= 2 * model::kFxKnobs)
                return -1;

            const int s = plan.slotOf (knob < model::kFxKnobs ? FxSource::Fx1 : FxSource::Fx2);

            if (s < 0)
                return -1;

            const auto code = plan.fx[static_cast<std::size_t> (s)].code;
            const int k = knob % model::kFxKnobs;

            if (code == kDelayType)
                return k == 0 || k == 1 ? fxByte (s, k) : (k == 5 ? fxByte (s, 2) : -1);

            if (isReverbType (code))
                return k == 0 ? fxByte (s, 0) : (k == 5 && ! plan.reverbSend ? fxByte (s, 5) : -1);

            if (code == kLofiType)
            {
                for (const auto& entry : kLofiKnobs)
                    if (entry.knob == k)
                        return fxByte (s, static_cast<int> (entry.source));
            }
            else if (const auto* table = knobTableFor (code))
            {
                for (std::size_t i = 0; i < table->count; ++i)
                    if (table->entries[i].knob == k)
                        return fxByte (s, table->entries[i].source);
            }

            return -1;
        }
    }

    void planLfos (const Usage& usage, TrackPlan& plan, SetExportReport& report)
    {
        const auto& sound = usage.part.track (usage.track);

        for (int lfo = 0; lfo < model::kNumLfos; ++lfo)
        {
            const auto dest = static_cast<mod::LfoDest> (static_cast<int> (sound.param (model::lfoParam (lfo, model::LfoField::Dest)) + 0.5f));

            if (dest == mod::LfoDest::Off
                || ! usage.any (model::lfoParam (lfo, model::LfoField::Depth), [] (float v) { return v != 0.0f; }))
                continue;

            const int target = targetOf (plan, sound, dest);
            plan.lfoTarget[static_cast<std::size_t> (lfo)] = target;

            const bool filterOff = (dest == mod::LfoDest::FilterFreq || dest == mod::LfoDest::FilterReso
                                    || dest == mod::LfoDest::FilterEnv) && plan.slotOf (FxSource::Filter) < 0;

            if (target < 0 && filterOff)
                report.leave ("LFO on a filter that is off (it does nothing here either)");
            else if (target < 0)
                report.leave ("LFO with a destination the machine does not have");
            else
                report.approximate ("LFO: speed, depth and waveform, check by ear");
        }
    }
}
