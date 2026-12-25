#include <decatrack/core/session/FxMapping.h>
#include <decatrack/core/fx/FxKnobs.h>

#include <cmath>
#include <cstdio>

namespace decatrack::session
{
    namespace
    {
        using fx::FxType;
        namespace k = fx::knobs;

        std::string format (const char* pattern, double value)
        {
            char text[32] {};
            std::snprintf (text, sizeof (text), pattern, value);
            return text;
        }

        std::string percent (double v) { return format ("%.0f%%", v * 100.0); }
        std::string signedPercent (double v) { return std::abs (v) < 0.005 ? "0%" : format ("%+.0f%%", v * 100.0); }
        std::string degrees (double v) { return format ("%.0fdeg", v * 180.0); }
        std::string hertz (double hz) { return hz < 10.0 ? format ("%.2fHz", hz) : format ("%.1fHz", hz); }

        std::string ms (double value)
        {
            if (value >= 1000.0)
                return format ("%.2fs", value / 1000.0);

            return value < 10.0 ? format ("%.1fms", value) : format ("%.0fms", value);
        }

        std::string frequency (double hz)
        {
            return hz < 1000.0 ? format ("%.0fHz", hz) : format (hz < 9995.0 ? "%.2fk" : "%.1fk", hz / 1000.0);
        }

        std::string db (double value) { return std::abs (value) < 0.05 ? "0dB" : format ("%+.1fdB", value); }

        std::string delayKnob (const fx::FxKnobValues& v, int knob)
        {
            switch (knob)
            {
                case 0:  return k::delaySync (v[3]) ? std::string (k::delayDivisionName (k::delayDivision (v[0]))) : ms (k::delayFreeMs (v[0]));
                case 1:  return percent (k::delayFeedback (v[1]));
                case 2:  return frequency (k::toneHz (v[2]));
                case 3:  return k::delaySync (v[3]) ? "ON" : "OFF";
                default: return percent (v[static_cast<std::size_t> (knob)]);
            }
        }

        std::string reverbKnob (const fx::FxKnobValues& v, int knob)
        {
            switch (knob)
            {
                case 0:  return format (k::reverbDecaySeconds (v[0]) < 10.0 ? "%.2fs" : "%.1fs", k::reverbDecaySeconds (v[0]));
                case 1:  return ms (k::reverbPreDelayMs (v[1]));
                case 2:  return frequency (k::reverbDampHz (v[2]));
                case 3:  return frequency (k::reverbLowCutHz (v[3]));
                default: return percent (v[static_cast<std::size_t> (knob)]);
            }
        }

        std::string modulationKnob (FxType type, const fx::FxKnobValues& v, int knob)
        {
            switch (knob)
            {
                case 0:  return percent (v[0]);
                case 1:  return hertz (k::modSpeedHz (v[1]));
                case 2:
                    if (type == FxType::Phaser)
                        return frequency (k::phaserCenterHz (v[2]));
                    return ms (type == FxType::Flanger ? k::flangerDelayMs (v[2]) : k::chorusDelayMs (v[2]));
                case 3:  return signedPercent (type == FxType::Phaser ? (2.0 * v[3] - 1.0) * 0.9 : k::modFeedback (v[3]));
                case 4:  return degrees (v[4]);
                default: return percent (v[5]);
            }
        }

        std::string compKnob (const fx::FxKnobValues& v, int knob)
        {
            switch (knob)
            {
                case 0:  return format ("%.1fdB", k::compThresholdDb (v[0]));
                case 1:  return format ("%.1f:1", k::compRatio (v[1]));
                case 2:  return ms (k::compAttackMs (v[2]));
                case 3:  return ms (k::compReleaseMs (v[3]));
                case 4:  return db (k::compMakeupDb (v[4]));
                default: return percent (v[5]);
            }
        }

        std::string lofiKnob (const fx::FxKnobValues& v, int knob)
        {
            switch (knob)
            {
                case 0:  return std::to_string (k::lofiBits (v[0])) + " bit";
                case 1:  return format ("/%.1f", 1.0 / k::lofiRateRatio (v[1]));
                case 2:  return db (k::lofiDriveDb (v[2]));
                case 3:  return frequency (k::toneHz (v[3]));
                default: return percent (v[5]);
            }
        }

        std::string spatialKnob (const fx::FxKnobValues& v, int knob)
        {
            switch (knob)
            {
                case 0: return percent (k::spatialWidth (v[0]));
                case 1:
                {
                    const double haas = k::spatialHaasMs (v[1]);
                    return std::abs (haas) < 0.05 ? std::string ("0ms") : (haas < 0.0 ? "L" : "R") + format ("%.1fms", std::abs (haas));
                }
                case 2:  return k::spatialMonoHz (v[2]) <= 0.0 ? std::string ("OFF") : frequency (k::spatialMonoHz (v[2]));
                default: return db (k::spatialGainDb (v[3]));
            }
        }

        std::string djEqKnob (const fx::FxKnobValues& v, int knob)
        {
            switch (knob)
            {
                case 0:  return frequency (k::djLowHz (v[0]));
                case 2:  return frequency (k::djHighHz (v[2]));
                default:
                {
                    const double gain = k::djGain (v[static_cast<std::size_t> (knob)]);
                    return gain <= 0.0 ? std::string ("KILL") : db (20.0 * std::log10 (gain));
                }
            }
        }

        std::string combKnob (const fx::FxKnobValues& v, int knob)
        {
            switch (knob)
            {
                case 0:
                {
                    constexpr const char* kNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
                    const int note = k::combNote (v[0]);
                    return kNames[note % 12] + std::to_string (note / 12 - 1); // note 60 = C4
                }
                case 1:  return format ("%+.2fst", (2.0 * v[1] - 1.0) * 2.0);
                case 2:  return frequency (k::toneHz (v[2]));
                case 3:  return percent (k::combFeedback (v[3]));
                default: return percent (v[5]);
            }
        }
    }

    const char* fxKnobName (fx::FxType type, int knob) noexcept
    {
        const char* name = fx::fxKnobInfo (type, knob).name;
        return name != nullptr ? name : "-";
    }

    bool fxKnobUsed (fx::FxType type, int knob) noexcept { return fx::fxKnobInfo (type, knob).name != nullptr; }

    std::string formatFxKnob (const fx::FxSlotSettings& slot, int knob)
    {
        if (! fxKnobUsed (slot.type, knob))
            return "-";

        switch (slot.type)
        {
            case FxType::Delay:   return delayKnob (slot.knobs, knob);
            case FxType::Reverb:  return reverbKnob (slot.knobs, knob);
            case FxType::Chorus:
            case FxType::Phaser:
            case FxType::Flanger: return modulationKnob (slot.type, slot.knobs, knob);
            case FxType::Comp:    return compKnob (slot.knobs, knob);
            case FxType::Lofi:    return lofiKnob (slot.knobs, knob);
            case FxType::Spatial: return spatialKnob (slot.knobs, knob);
            case FxType::DjEq:    return djEqKnob (slot.knobs, knob);
            case FxType::Comb:    return combKnob (slot.knobs, knob);
            case FxType::Off:     break;
        }

        return "-";
    }

    fx::FxSlotSettings partFxSlot (const model::TrackSound& sound, int slot) noexcept
    {
        fx::FxSlotSettings settings;
        settings.type = fx::fxTypeFromValue (sound.param (model::fxTypeParam (slot)));

        for (int knob = 0; knob < fx::kFxKnobs; ++knob)
            settings.knobs[static_cast<std::size_t> (knob)] = sound.param (model::fxKnobParam (slot, knob));

        return settings;
    }

    void setFxType (model::TrackSound& sound, int slot, float typeValue) noexcept
    {
        const auto type = fx::fxTypeFromValue (typeValue);

        if (type == fx::fxTypeFromValue (sound.param (model::fxTypeParam (slot))))
            return;

        sound.setParam (model::fxTypeParam (slot), static_cast<float> (static_cast<int> (type)));
        const auto defaults = fx::fxDefaultKnobs (type);

        for (int knob = 0; knob < fx::kFxKnobs; ++knob)
            sound.setParam (model::fxKnobParam (slot, knob), static_cast<float> (defaults[static_cast<std::size_t> (knob)]));
    }
}
