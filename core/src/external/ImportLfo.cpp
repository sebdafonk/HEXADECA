#include "ImportContext.h"

#include <algorithm>

// LFO d'une piste source. SETUP : PMTR (octets 0..2), WAVE (3..5), MULT (24..26), TRIG (27..29). PMTR est
// la position du réglage visé dans le bloc de verrous d'un pas.
namespace decatrack::external
{
    namespace
    {
        using mod::LfoDest;

        constexpr std::size_t kDestByte = 0, kWaveByte = 3, kMultByte = 24, kTrigByte = 27;
        constexpr int kPitch = 0, kStart = 1, kLength = 2, kVolume = 15, kBalance = 16;

        struct Target
        {
            LfoDest dest = LfoDest::Off;
            float perStep = 0.0f; // profondeur DecaTrack d'une unité de DEP (DEP : écart en unités du réglage)
        };

        // Réglage knob d'un effet de la piste source.
        Target effectTarget (const TrackTone& tone, std::uint8_t code, int slot, int knob) noexcept
        {
            constexpr float kUnit = 2.0f / 127.0f; // la demi-plage d'un réglage vaut 1

            if (code == kFilterType && tone.filter.slot == slot)
            {
                if (knob == 0 || (knob == 1 && ! tone.filter.highPass))
                    return { LfoDest::FilterFreq, 1.0f / 64.0f }; // BASE (ou WIDTH d'un passe-bas seul)
                if (knob == 2)
                    return { LfoDest::FilterReso, kUnit };
                if (knob == 3)
                    return { LfoDest::FilterEnv, 1.0f / 64.0f };
            }
            else if ((tone.reverb.imported >> slot & 1u) != 0 && isReverbType (code))
            {
                if (knob == 0)
                    return { mod::fxKnobDest (slot, 0), kUnit };
                if (knob == 5 && (tone.reverb.send >> slot & 1u) == 0)
                    return { mod::fxKnobDest (slot, 5), kUnit };
            }
            else if (code == 8) // delay : TIME, FB, VOL
            {
                if (knob == 0 || knob == 1)
                    return { mod::fxKnobDest (slot, knob), kUnit };
                if (knob == 2)
                    return { mod::fxKnobDest (slot, 5), kUnit };
            }
            else if (code == 28) // lo-fi
            {
                for (const auto& k : kLofiKnobs)
                    if (static_cast<int> (k.source) == knob)
                        return { mod::fxKnobDest (slot, k.knob), kUnit };
            }

            return {};
        }

        Target target (const TrackTone& tone, int parameter, const std::array<std::uint8_t, 2>& effects,
                       bool sliceMode) noexcept
        {
            switch (parameter)
            {
                case kPitch:   return { LfoDest::Pitch, 1.0f / (5.0f * 24.0f) };
                case kStart:   return sliceMode ? Target {} : Target { LfoDest::Start, 2.0f / 127.0f };
                case kLength:  return { LfoDest::Length, 2.0f / 127.0f };
                case kVolume:  return { LfoDest::Volume, 2.0f / 127.0f };
                case kBalance: return { LfoDest::Pan, 1.0f / 64.0f };
                default:       break;
            }

            const int knob = parameter - static_cast<int> (kLockFx);

            if (knob < 0 || knob >= 2 * model::kFxKnobs)
                return {};

            const int slot = knob / model::kFxKnobs;
            return effectTarget (tone, effects[static_cast<std::size_t> (slot)], slot, knob % model::kFxKnobs);
        }

        // Forme : ordre supposé pour les premières et le hasard ; les formes dessinées sont à 11..18.
        mod::LfoWave waveFrom (std::uint8_t value, bool& approximate) noexcept
        {
            constexpr mod::LfoWave kFirst[] = { mod::LfoWave::Triangle, mod::LfoWave::Sine, mod::LfoWave::Square,
                                                mod::LfoWave::Saw, mod::LfoWave::Exp, mod::LfoWave::Ramp };

            if (value < std::size (kFirst))
                return kFirst[value];

            if (value == 10)
                return mod::LfoWave::Random;

            approximate = true;
            return value >= 11 ? mod::LfoWave::Design : mod::LfoWave::Triangle;
        }

        // FREE, TRIG, HOLD, ONE, HALF, puis les trois SYNC, ramenés au plus proche.
        mod::LfoTrigMode trigFrom (std::uint8_t value) noexcept
        {
            constexpr mod::LfoTrigMode kModes[] = { mod::LfoTrigMode::Free, mod::LfoTrigMode::Trig, mod::LfoTrigMode::Hold,
                                                    mod::LfoTrigMode::One, mod::LfoTrigMode::Half, mod::LfoTrigMode::Free,
                                                    mod::LfoTrigMode::One, mod::LfoTrigMode::Half };
            return value < std::size (kModes) ? kModes[value] : mod::LfoTrigMode::Free;
        }
    }

    void importLfos (ImportReport& report, model::TrackSound& sound, TrackTone& tone, const std::uint8_t* main,
                     const std::uint8_t* setup, const std::array<std::uint8_t, 2>& effects, bool sliceMode,
                     unsigned locked, bool used)
    {
        using model::LfoField;

        for (int lfo = 0; lfo < model::kNumLfos; ++lfo)
        {
            const auto l = static_cast<std::size_t> (lfo);
            const int speed = main[l], depth = main[l + 3];

            if (depth == 0 && (locked >> lfo & 1u) == 0)
                continue;

            const auto to = target (tone, setup[kDestByte + l], effects, sliceMode);

            if (to.dest == LfoDest::Off)
            {
                report.ignore ("LFO with a destination HEXADECA does not have", used ? 1 : 0);
                continue;
            }

            auto& info = tone.lfos[l];
            info = { true, to.dest, to.perStep, 0, setup[kMultByte + l] };

            // SPD va jusqu'à 127 sur la machine, 64 ici : moitié moins vite, multiplicateur doublé.
            while ((speed >> info.shift) > 64 && info.mult + info.shift < mod::kLfoMultsPerMode - 1)
                ++info.shift;

            const auto set = [&] (LfoField field, float value) { sound.setParam (model::lfoParam (lfo, field), value); };
            bool approximate = false;
            const auto wave = waveFrom (setup[kWaveByte + l], approximate);

            set (LfoField::Speed, std::min (64.0f, static_cast<float> (speed >> info.shift)));
            set (LfoField::Mult, static_cast<float> (std::min (info.mult + info.shift, mod::kLfoMultsPerMode - 1)));
            set (LfoField::Depth, std::min (1.0f, static_cast<float> (depth) * to.perStep));
            set (LfoField::Dest, static_cast<float> (to.dest));
            set (LfoField::Wave, static_cast<float> (wave));
            set (LfoField::Trig, static_cast<float> (trigFrom (setup[kTrigByte + l])));
            report.ignore ("LFO: speed, depth and waveform are approximate, check by ear", used ? 1 : 0);
            report.ignore ("LFO waveform drawn or unknown: not the same shape", used && approximate ? 1 : 0);
            report.ignore ("LFO synced to the pattern: nearest mode used", used && setup[kTrigByte + l] >= 5 ? 1 : 0);
        }
    }
}
