#include <decatrack/core/session/ControlMapping.h>
#include <decatrack/core/session/FxMapping.h>
#include <decatrack/core/fx/FxKnobs.h>
#include <decatrack/core/model/MixSettings.h>
#include <decatrack/core/midi/MidiSettings.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace decatrack::session
{
    namespace
    {
        using model::ParamId;

        std::string format (const char* pattern, double value)
        {
            char text[32] {};
            std::snprintf (text, sizeof (text), pattern, value);
            return text;
        }

        float clamp01 (float v) noexcept { return v >= 0.0f ? (v <= 1.0f ? v : 1.0f) : 0.0f; } // NaN -> 0

        bool isTime (ParamId id) noexcept
        {
            return id == ParamId::Attack || id == ParamId::Decay || id == ParamId::Release
                || id == ParamId::FilterAttack || id == ParamId::FilterDecay;
        }

        bool isExponential (ParamId id) noexcept
        {
            switch (id)
            {
                case ParamId::Gate:
                case ParamId::RetrigTime:
                case ParamId::MidiLen:
                case ParamId::FilterFreq:
                case ParamId::FilterHighCut:
                case ParamId::EqLowFreq:
                case ParamId::EqMidFreq:
                case ParamId::EqHighFreq: return true;
                default:                  return false;
            }
        }

        bool isFrequency (ParamId id) noexcept
        {
            return isExponential (id) && id != ParamId::Gate && id != ParamId::RetrigTime && id != ParamId::MidiLen;
        }

        // Machine MIDI : tous les reglages sont des entiers, sauf la longueur (exponentielle) et le masque.
        bool isMidiInteger (ParamId id) noexcept
        {
            return id >= ParamId::MidiNote && id != ParamId::MidiLen && id != ParamId::ArpMask;
        }

        std::string noteName (int note)
        {
            constexpr const char* kNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
            const int n = note < 0 ? 0 : (note > 127 ? 127 : note);
            return std::string (kNames[n % 12]) + std::to_string (n / 12 - 2); // 60 = C3
        }

        std::string signedInt (int v) { return v == 0 ? std::string ("0") : (v > 0 ? "+" : "") + std::to_string (v); }

        std::string formatMidi (ParamId id, double v)
        {
            const auto i = static_cast<int> (std::lround (v));
            const bool ctrl = id >= ParamId::MidiPitchBend && id <= static_cast<ParamId> (static_cast<int> (ParamId::MidiCc1) + 9);

            if (ctrl || id == ParamId::MidiBank || id == ParamId::MidiProgram || id == ParamId::MidiSubBank)
                return i < 0 ? std::string ("OFF") : std::to_string (i);

            if (id >= ParamId::ArpStep1 && id <= model::arpStepParam (model::kNumArpSteps - 1))
                return signedInt (i);

            if (id >= ParamId::MidiCcNum1)
                return "CC" + std::to_string (i);

            switch (id)
            {
                case ParamId::MidiNote:      return noteName (i);
                case ParamId::MidiLen:       return v >= model::kMidiLenInfinite ? std::string ("INF") : format ("%.3g stp", v);
                case ParamId::MidiNote2:
                case ParamId::MidiNote3:
                case ParamId::MidiNote4:     return i == 0 ? std::string ("-") : signedInt (i);
                case ParamId::ArpTranspose:  return signedInt (i);
                case ParamId::ArpLegato:     return i != 0 ? "ON" : "OFF";
                case ParamId::ArpMode:       return midi::arpModeName (i);
                case ParamId::ArpRange:      return std::to_string (i) + "OCT";
                case ParamId::MidiChannel:   return i == 0 ? std::string ("TRK") : (i >= 17 ? std::string ("OFF") : std::to_string (i));
                case ParamId::ArpScale:      return midi::arpScaleName (i);
                case ParamId::ArpRoot:       return noteName (i).substr (0, noteName (i).size() - 2);
                default:                     return std::to_string (i);
            }
        }

        bool isGainDb (ParamId id) noexcept
        {
            return id == ParamId::EqLowGain || id == ParamId::EqMidGain || id == ParamId::EqHighGain;
        }

        std::string formatTime (double ms)
        {
            return ms < 1000.0 ? format ("%.0fms", ms) : format ("%.2fs", ms / 1000.0);
        }

        std::string formatFilterType (double v)
        {
            constexpr const char* kNames[] = { "OFF", "LP", "BP", "HP", "NTCH" };
            const auto i = static_cast<int> (v + 0.5);
            return kNames[i < 0 ? 0 : (i > 4 ? 4 : i)];
        }

        // Module 2.10 : choix des machines sans sample.
        bool isMachineChoice (ParamId id) noexcept
        {
            return id == ParamId::InSource || id == ParamId::InSource2 || id == ParamId::LoopQuant || id == ParamId::LoopMonitor
                   || id == ParamId::RecSource || id == ParamId::RecQuant // module 2.9
                   || id == ParamId::RecTrig || id == ParamId::RecLoop || id == ParamId::RecSource2
                   || (id >= ParamId::LoopPlayQuant && id <= ParamId::LoopOp);
        }

        std::string formatMachine (ParamId id, double v)
        {
            constexpr const char* kInputs[] = { "A+B", "A", "B", "AB SUM", "-", "C+D", "C", "D", "CD SUM" }; // Thru
            constexpr const char* kRecInputs[] = { "A B", "A", "B", "A+B", "-", "C D", "C", "D", "C+D" };
            constexpr const char* kQuants[] = { "OFF", "1/16", "1/4", "BAR", "PTN" };
            constexpr const char* kMonitors[] = { "AUTO", "ON", "OFF" };
            const auto i = static_cast<int> (v + 0.5); // v déjà borné par clampParam

            switch (id)
            {
                case ParamId::InSource:
                case ParamId::InSource2:     return kInputs[i];
                case ParamId::RecSource:     return kRecInputs[i];
                case ParamId::RecTrig:       { constexpr const char* n[] = { "ONE", "ONE2", "HOLD" }; return n[i]; }
                case ParamId::RecLoop:       return i != 0 ? "ON" : "OFF";
                case ParamId::RecSource2:    return i == 0 ? std::string ("-") : (i == 1 ? std::string ("MAIN") : "T" + std::to_string (i - 1));
                case ParamId::LoopDirection: { constexpr const char* n[] = { "FWD", "REV", "PING" }; return n[i]; }
                case ParamId::LoopLength:    return "X" + std::to_string (1 << i);
                case ParamId::LoopOp:        return i != 0 ? "GAIN" : "DUB";
                case ParamId::LoopQuant:
                case ParamId::RecQuant:
                case ParamId::LoopPlayQuant: return kQuants[i];
                default:                     return kMonitors[i];
            }
        }

        // Paramètres de LFO (module 2.5).
        bool isLfoInteger (ParamId id) noexcept
        {
            if (! model::isLfoParam (id) || model::isLfoDesignParam (id))
                return false;

            const auto field = model::lfoField (id);
            return field != model::LfoField::Depth && field != model::LfoField::Phase;
        }

        std::string formatLfo (ParamId id, double v)
        {
            constexpr const char* kDests[] = { "OFF", "PTCH", "VOL", "PAN", "FREQ", "RESO", "FENV",
                                               "LOWG", "MIDG", "HIG", "STRT", "LEN", "RATE",
                                               "F1A", "F1B", "F1C", "F1D", "F1E", "F1F",
                                               "F2A", "F2B", "F2C", "F2D", "F2E", "F2F" };
            constexpr const char* kWaves[] = { "TRI", "SINE", "SQR", "SAW", "EXP", "RAMP", "RND", "DSGN" };
            constexpr const char* kTrigs[] = { "FREE", "TRIG", "HOLD", "ONE", "HALF" };
            const auto pick = [] (const char* const* names, int count, double value)
            {
                const auto i = static_cast<int> (value + 0.5);
                return std::string (names[i < 0 ? 0 : (i >= count ? count - 1 : i)]);
            };

            if (model::isLfoDesignParam (id))
                return std::abs (v) < 0.005 ? "0" : format ("%+.2f", v);

            switch (model::lfoField (id))
            {
                case model::LfoField::Speed: return std::abs (v) < 0.5 ? "0" : format ("%+.0f", v);
                case model::LfoField::Mult:
                {
                    const auto m = static_cast<int> (v + 0.5);
                    return std::string (m >= 12 ? "FIX x" : "BPM x") + std::to_string (1 << (m % 12));
                }
                case model::LfoField::Depth: return std::abs (v) < 0.0005 ? "0%" : format ("%+.1f%%", v * 100.0);
                case model::LfoField::Dest:  return pick (kDests, 25, v);
                case model::LfoField::Wave:  return pick (kWaves, 8, v);
                case model::LfoField::Trig:  return pick (kTrigs, 5, v);
                case model::LfoField::Phase: return format ("%.0fdeg", v * 360.0);
            }

            return {};
        }

        std::string formatFrequency (double hz)
        {
            return hz < 1000.0 ? format ("%.0fHz", hz) : format (hz < 9995.0 ? "%.2fk" : "%.1fk", hz / 1000.0);
        }
    }

    float paramToKnob (ParamId id, float value) noexcept
    {
        const auto& info = model::paramInfo (id);
        const float v = model::clampParam (id, value);

        if (model::isFxParam (id) && model::fxKnobOf (id) < 0) // type d'effet : ordre de la liste
        {
            const int slot = model::fxSlotOf (id);
            return clamp01 (static_cast<float> (fxChoicePosition (slot, static_cast<int> (std::round (v))))
                            / static_cast<float> (fxChoiceCount (slot) - 1));
        }

        if (isTime (id))
            return clamp01 (std::cbrt (v / info.maxValue));

        if (isExponential (id))
            return clamp01 (std::log2 (v / info.minValue) / std::log2 (info.maxValue / info.minValue));

        return clamp01 ((v - info.minValue) / (info.maxValue - info.minValue));
    }

    float knobToParam (ParamId id, float knob) noexcept
    {
        const auto& info = model::paramInfo (id);
        const float k = clamp01 (knob);
        float v = 0.0f;

        if (model::isFxParam (id) && model::fxKnobOf (id) < 0)
        {
            const int slot = model::fxSlotOf (id);
            const int position = static_cast<int> (std::round (k * static_cast<float> (fxChoiceCount (slot) - 1)));
            return static_cast<float> (fxChoiceAt (slot, position));
        }

        if (isTime (id))
            v = k * k * k * info.maxValue;
        else if (isExponential (id))
            v = info.minValue * std::exp2 (k * std::log2 (info.maxValue / info.minValue));
        else
            v = info.minValue + k * (info.maxValue - info.minValue);

        if (model::isFxParam (id)) // module 2.6
        {
            v = std::round (v * 1000.0f) / 1000.0f;
        }
        else if (model::isLfoParam (id))
        {
            if (isLfoInteger (id))
                v = std::round (v);
            else if (model::isLfoDesignParam (id))
                v = std::round (v * 100.0f) / 100.0f;
            else if (model::lfoField (id) == model::LfoField::Depth)
                v = std::round (v * 1000.0f) / 1000.0f;
            else
                v = std::round (v * 360.0f) / 360.0f; // phase au degré
        }
        else if (id == ParamId::Pitch || id == ParamId::Slice || id == ParamId::FilterType || isFrequency (id)
                 || isMachineChoice (id) || id == ParamId::RecLength || id == ParamId::RateMode || id == ParamId::RetrigCount
                 || id == ParamId::TrigCount || id == ParamId::SliceCount || isMidiInteger (id)
                 || id == ParamId::RecFadeIn || id == ParamId::RecFadeOut)
            v = std::round (v);
        else if (id == ParamId::LoopFeedback || id == ParamId::LoopMonitorLevel || id == ParamId::DelaySend
                 || id == ParamId::ReverbSend)
            v = std::round (v * 1000.0f) / 1000.0f;
        else if (id == ParamId::InGain || id == ParamId::InGain2)
            v = std::round (v * 128.0f) / 128.0f; // 0,5 (0 dB) tombe juste
        else if (id == ParamId::Loop || id == ParamId::Stretch)
            v = std::round (v); // OFF / ON / AUTO (et BEAT pour Stretch)
        else if (id == ParamId::Rate)
            v = std::round (v * 10.0f) / 10.0f; // au dixième : -1.0 .. +1.0
        else if (id == ParamId::FilterEnvDepth)
            v = std::round (v * 100.0f) / 100.0f;
        else if (isGainDb (id))
            v = std::round (v * 10.0f) / 10.0f;

        return model::clampParam (id, v);
    }

    std::string formatParam (ParamId id, float value)
    {
        const double v = model::clampParam (id, value);

        if (id >= ParamId::MidiNote)
            return formatMidi (id, v);

        if (id == ParamId::RecLength)
            return v < 0.5 ? std::string ("MAX") : format ("%.0f", v);

        if (model::isLfoParam (id))
            return formatLfo (id, v);

        if (id == ParamId::Fx1Type && v > kFx1Filter - 0.5 && v < kFx1Eq + 0.5)
            return v < kFx1Eq - 0.5 ? "FILTER" : "EQ";

        if (model::isFxParam (id)) // sans le type : voir formatFxParam (FxMapping.h)
            return model::fxKnobOf (id) < 0 ? std::string (fx::fxTypeName (fx::fxTypeFromValue (v))) : format ("%.0f%%", v * 100.0);

        if (isMachineChoice (id))
            return formatMachine (id, v);

        if (id == ParamId::LoopFeedback || id == ParamId::LoopMonitorLevel || id == ParamId::DelaySend
            || id == ParamId::ReverbSend)
            return format ("%.0f%%", v * 100.0);

        if (id == ParamId::RecFadeIn || id == ParamId::RecFadeOut)
            return format ("%.0f", v);

        if (id == ParamId::InGain || id == ParamId::InGain2)
        {
            const double gain = model::inputGainFromUnit (static_cast<float> (v));
            return gain < 0.0005 ? std::string ("-inf") : format ("%+.1fdB", 20.0 * std::log10 (gain));
        }

        switch (id)
        {
            case ParamId::Pitch:   return std::abs (v) < 0.5 ? "0" : format (v > 0.0 ? "+%.0f" : "%.0f", v);
            case ParamId::Pan:     return std::abs (v) < 0.005 ? "C" : format (v < 0.0 ? "L%.0f" : "R%.0f", std::abs (v) * 100.0);
            case ParamId::Loop:    return v >= 1.5 ? "AUTO" : (v >= 0.5 ? "ON" : "OFF");
            case ParamId::Stretch: return v >= 2.5 ? "AUTO" : (v >= 1.5 ? "BEAT" : (v >= 0.5 ? "ON" : "OFF"));
            case ParamId::Slice:   return v < 0.5 ? "OFF" : format ("%.0f", v);
            case ParamId::Rate:    return std::abs (v) < 0.05 ? "0.0" : format ("%.1f", v);
            case ParamId::RateMode: return v >= 0.5 ? "TIME" : "PTCH";
            case ParamId::Gate:
            case ParamId::RetrigTime: return format ("%.3g stp", v);
            case ParamId::RetrigCount: return v < 0.5 ? std::string ("OFF") : format ("%.0f", v);
            case ParamId::TrigCount:   return format ("x%.0f", v);
            case ParamId::SliceCount:  return format ("%.0f", v);
            case ParamId::Attack:
            case ParamId::Decay:
            case ParamId::Release:
            case ParamId::FilterAttack:
            case ParamId::FilterDecay: return formatTime (v);
            case ParamId::FilterType:  return formatFilterType (v);
            case ParamId::FilterFreq:
            case ParamId::EqLowFreq:
            case ParamId::EqMidFreq:
            case ParamId::EqHighFreq:  return formatFrequency (v);
            case ParamId::FilterHighCut: return v >= 19999.0 ? std::string ("OFF") : formatFrequency (v);
            case ParamId::FilterEnvDepth: return std::abs (v) < 0.005 ? "0" : format ("%+.2f", v);
            case ParamId::EqLowGain:
            case ParamId::EqMidGain:
            case ParamId::EqHighGain:  return std::abs (v) < 0.05 ? "0dB" : format ("%+.1fdB", v);
            case ParamId::FilterReso:
            case ParamId::Start:
            case ParamId::Length:
            case ParamId::Volume:
            case ParamId::Sustain:
            case ParamId::Count:   break;
            default:               break; // LFO : plus haut
        }

        return format ("%.2f", v);
    }

    std::string formatParamFor (model::MachineType machine, ParamId id, float value)
    {
        if (model::isMidiMachine (machine) && model::isLfoParam (id) && ! model::isLfoDesignParam (id)
            && model::lfoField (id) == model::LfoField::Dest)
        {
            constexpr const char* kNames[] = { "OFF", "PB", "AT", "CC1", "CC2", "CC3", "CC4", "CC5", "CC6", "CC7", "CC8",
                                               "CC9", "CC10", "VEL" };
            const auto i = static_cast<int> (std::lround (model::clampParam (id, value)));
            return i < 14 ? kNames[i] : "-";
        }

        return formatParam (id, value);
    }

    float levelDbToKnob (float db) noexcept
    {
        const float range = model::kMixLevelMaxDb - model::kMixLevelMinDb;
        const float d = model::clampMixLevel (db);
        return clamp01 (1.0f - std::sqrt ((model::kMixLevelMaxDb - d) / range));
    }

    float knobToLevelDb (float knob) noexcept
    {
        const float range = model::kMixLevelMaxDb - model::kMixLevelMinDb;
        const float r = 1.0f - clamp01 (knob);
        return model::clampMixLevel (model::kMixLevelMaxDb - r * r * range);
    }

    std::string formatLevelDb (float db)
    {
        const float d = model::clampMixLevel (db);
        return d <= model::kMixLevelMinDb ? std::string ("-inf dB") : format ("%+.1f dB", d);
    }
}
