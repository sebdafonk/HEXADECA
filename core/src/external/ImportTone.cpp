#include "ImportContext.h"

#include <decatrack/core/session/FxMapping.h>

#include <algorithm>
#include <cmath>

// Filtre et reverbs d'une piste source, et leurs verrous. Les courbes de la machine ne sont pas
// connues : valeurs approchées.
namespace decatrack::external
{
    namespace
    {
        using model::ParamId;

        constexpr int kBase = 0, kWidth = 1, kResonance = 2, kDepth = 3, kAttack = 4, kDecay = 5;
        constexpr int kTime = 0, kReverbHigh = 3, kReverbLow = 4, kReverbMix = 5;
        // Réglages de la reverb DecaTrack : DCAY, PRE, DAMP, LOWC, WDTH, MIX.
        constexpr int kDecayKnob = 0, kPreKnob = 1, kDampKnob = 2, kLowCutKnob = 3, kWidthKnob = 4, kMixKnob = 5;

        float unit (int value) noexcept { return static_cast<float> (value) / 127.0f; }
        float depthOctaves (std::uint8_t value) noexcept { return std::clamp ((value - 64) / 8.0f, -8.0f, 8.0f); }

        float timeParam (ParamId id, float ms) noexcept { return model::clampParam (id, ms); }

        void filterLocks (const std::uint8_t* locks, const FilterInfo& filter, ToneLocks& out) noexcept
        {
            if (filter.slot < 0 || (! filter.highPass && ! filter.lowPass))
                return;

            const auto* knobs = locks + kLockFx + 6 * static_cast<std::size_t> (filter.slot);
            const int base = knobs[kBase] != kNoLock ? knobs[kBase] : filter.base;
            const int width = knobs[kWidth] != kNoLock ? knobs[kWidth] : filter.width;
            const bool moved = knobs[kBase] != kNoLock || knobs[kWidth] != kNoLock;

            if (moved && filter.highPass)
            {
                out.add (ParamId::FilterFreq, cutoffHz (base));

                if (filter.lowPass)
                    out.add (ParamId::FilterHighCut, cutoffHz (base + width));
            }
            else if (moved)
                out.add (ParamId::FilterFreq, cutoffHz (base + width));

            out.consumed += (knobs[kBase] != kNoLock ? 1 : 0) + (knobs[kWidth] != kNoLock ? 1 : 0);

            const auto take = [&] (int knob, ParamId id, float value)
            {
                if (knobs[knob] != kNoLock)
                {
                    out.add (id, value);
                    ++out.consumed;
                }
            };

            take (kResonance, ParamId::FilterReso, unit (knobs[kResonance]));
            take (kDepth, ParamId::FilterEnvDepth, depthOctaves (knobs[kDepth]));
            take (kAttack, ParamId::FilterAttack, timeParam (ParamId::FilterAttack, attackMs (knobs[kAttack])));
            take (kDecay, ParamId::FilterDecay, timeParam (ParamId::FilterDecay, releaseMs (knobs[kDecay])));
        }

        void reverbLocks (const std::uint8_t* locks, const ReverbInfo& reverb, ToneLocks& out) noexcept
        {
            for (int slot = 0; slot < model::kNumFxSlots; ++slot)
            {
                if ((reverb.imported >> slot & 1u) == 0)
                    continue;

                const auto* knobs = locks + kLockFx + 6 * static_cast<std::size_t> (slot);
                const auto take = [&] (int knob, ParamId id, float value)
                {
                    if (knobs[knob] != kNoLock)
                    {
                        out.add (id, value);
                        ++out.consumed;
                        ++out.reverb;
                    }
                };

                take (kTime, model::fxKnobParam (slot, kDecayKnob), unit (knobs[kTime]));
                take (kReverbHigh, model::fxKnobParam (slot, kLowCutKnob), unit (knobs[kReverbHigh]));
                take (kReverbLow, model::fxKnobParam (slot, kDampKnob), 1.0f - unit (knobs[kReverbLow]));
                // MIXF = SEND : le verrou dose ce qui entre, la queue continue.
                const bool send = (reverb.send >> slot & 1u) != 0;
                take (kReverbMix, send ? ParamId::ReverbSend : model::fxKnobParam (slot, kMixKnob), unit (knobs[kReverbMix]));
            }
        }
    }

    float cutoffHz (int value) noexcept
    {
        const int position = std::clamp (value, 0, 127);
        return position >= 127 ? 20000.0f
                               : static_cast<float> (20.0 * std::pow (1000.0, static_cast<double> (position) / 127.0));
    }

    void importFilter (ImportReport& report, model::TrackSound& sound, const FilterInfo& filter,
                       const std::uint8_t* values, const std::uint8_t* setup, bool used)
    {
        if (! filter.highPass && ! filter.lowPass)
            return; // filtre ouvert : rien à reprendre

        const auto set = [&] (ParamId id, float value) { sound.setParam (id, value); };
        const auto type = filter.highPass ? fx::FilterType::HighPass : fx::FilterType::LowPass;

        set (ParamId::FilterType, static_cast<float> (static_cast<int> (type)));
        set (ParamId::FilterFreq, cutoffHz (filter.highPass ? filter.base : filter.base + filter.width));
        set (ParamId::FilterHighCut, filter.highPass && filter.lowPass ? cutoffHz (filter.base + filter.width) : 20000.0f);
        set (ParamId::FilterReso, unit (values[kResonance]));
        set (ParamId::FilterEnvDepth, depthOctaves (values[kDepth]));
        set (ParamId::FilterAttack, timeParam (ParamId::FilterAttack, attackMs (values[kAttack])));
        set (ParamId::FilterDecay, timeParam (ParamId::FilterDecay, releaseMs (values[kDecay])));

        if (filter.slot == 0) // FILTER choisi dans la liste de FX1
            set (ParamId::Fx1Type, static_cast<float> (session::kFx1Filter));

        report.ignore ("filter: cutoff, resonance and envelope are approximate", used ? 1 : 0);
        report.ignore ("filter: 24 dB slope imported as 12 dB",
                       used && ((filter.highPass && setup[0] != 0) || (filter.lowPass && setup[1] != 0)) ? 1 : 0);
        report.ignore ("filter distortion (DIST)", used && setup[5] != 0 ? 1 : 0);
        report.ignore ("filter after FX1: applied before it", used && filter.slot > 0 ? 1 : 0);
    }

    void importReverb (ImportReport& report, model::TrackSound& sound, int slot, std::uint8_t code,
                       const std::uint8_t* values, const std::uint8_t* setup, bool used, bool dosed, ReverbInfo& reverb)
    {
        if (values[kReverbMix] == 0 && ! dosed)
            return; // aucun envoi : l'effet ne s'entend pas sur la machine

        const bool send = setup[5] != 0; // MIXF
        setFx (sound, slot, fx::FxType::Reverb);
        const auto set = [&] (int knob, float value) { sound.setParam (model::fxKnobParam (slot, knob), value); };

        set (kDecayKnob, unit (values[kTime]));
        set (kPreKnob, code == kDarkType ? unit (setup[0]) : 0.0f); // PRE : la reverb sombre seule
        set (kDampKnob, 1.0f - unit (values[kReverbLow]));
        set (kLowCutKnob, unit (values[kReverbHigh]));
        set (kWidthKnob, 1.0f - unit (setup[2])); // MONO
        // En envoi, le son sec reste entier (dosage à 0,5 : sec et reverb entiers).
        set (kMixKnob, send ? 0.5f : unit (values[kReverbMix]));

        if (send)
            sound.setParam (ParamId::ReverbSend, unit (values[kReverbMix]));

        reverb.imported |= 1u << slot;
        reverb.send |= send ? 1u << slot : 0u;
        report.ignore ("reverb: one reverb type, time and tone are approximate", used ? 1 : 0);
    }

    ToneLocks toneLocks (const std::uint8_t* locks, const TrackTone& tone) noexcept
    {
        ToneLocks out;
        filterLocks (locks, tone.filter, out);
        reverbLocks (locks, tone.reverb, out);

        // LFO : SPD1..3 (octets 6..8) et DEP1..3 (9..11).
        for (int lfo = 0; lfo < model::kNumLfos; ++lfo)
        {
            const auto& info = tone.lfos[static_cast<std::size_t> (lfo)];

            if (! info.imported)
                continue;

            if (const auto speed = locks[6 + lfo]; speed != kNoLock)
            {
                out.add (model::lfoParam (lfo, model::LfoField::Speed),
                         std::min (64.0f, static_cast<float> (speed >> info.shift)));
                ++out.consumed;
            }

            if (const auto depth = locks[9 + lfo]; depth != kNoLock)
            {
                out.add (model::lfoParam (lfo, model::LfoField::Depth),
                         std::min (1.0f, static_cast<float> (depth) * info.depthPerStep));
                ++out.consumed;
            }
        }

        return out;
    }
}
