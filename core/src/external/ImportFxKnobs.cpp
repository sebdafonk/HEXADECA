#include "ImportContext.h"
#include "ImportFxKnobs.h"

#include <decatrack/core/session/FxMapping.h>

#include <algorithm>
#include <cmath>

// Effets de la machine repris avec leurs réglages : chorus, flanger, phaser, compresseur, DJ EQ,
// comb, spatializer (largeur seulement) et EQ à deux bandes (vers l'EQ à trois bandes).
namespace decatrack::external
{
    namespace
    {
        // Réglages A..F de DecaTrack : CHO et FLG (DEPT, SPD, DLY, FB, WDTH, MIX), PHS (DEPT, SPD, FREQ, FB,
        // WDTH, MIX), CMP (THR, RAT, ATK, REL, GAIN, MIX), SPAT (WDTH...). Octets de la machine :
        // chorus et flanger DEL, DEP, SPD, FB, WID, MIX ; phaser CNTR, DEP, SPD, FB, WID, MIX ;
        // comp ATK, REL, THRS, RAT, GAIN, MIX ; spatializer INP, DPTH, WDTH, HP, LP, SEND.
        constexpr KnobTable kChorus { fx::FxType::Chorus, { { { 1, 0, false }, { 2, 1, false }, { 0, 2, false },
                                                            { 3, 3, true }, { 4, 4, false }, { 5, 5, false } } }, 6 };
        constexpr KnobTable kFlanger { fx::FxType::Flanger, { { { 1, 0, false }, { 2, 1, false }, { 0, 2, false },
                                                              { 3, 3, false }, { 4, 4, false }, { 5, 5, false } } }, 6 };
        constexpr KnobTable kPhaser { fx::FxType::Phaser, { { { 1, 0, false }, { 2, 1, false }, { 0, 2, false },
                                                             { 3, 3, false }, { 4, 4, false }, { 5, 5, false } } }, 6 };
        constexpr KnobTable kComp { fx::FxType::Comp, { { { 2, 0, false }, { 3, 1, false }, { 0, 2, false },
                                                         { 1, 3, false }, { 4, 4, false }, { 5, 5, false } } }, 6 };
        constexpr KnobTable kSpatial { fx::FxType::Spatial, { { { 1, 0, true } } }, 1 };
        // DJ EQ : LSF, -, HSF, LOWG, MIDG, HIG ; comb : PTCH, TUNE, LP, FB, MIX (ordre lu dans des projets).
        constexpr KnobTable kDjEq { fx::FxType::DjEq, { { { 0, 0, false }, { 2, 2, false }, { 3, 3, false, true },
                                                         { 4, 4, false, true }, { 5, 5, false, true } } }, 5 };
        constexpr KnobTable kComb { fx::FxType::Comb, { { { 0, 0, false }, { 1, 1, false, true }, { 2, 2, false },
                                                         { 3, 3, false }, { 4, 5, false } } }, 5 };

        // EQ à deux bandes : FRQ1, GN1, Q1, FRQ2, GN2, Q2 ; SETUP : TYP1 en 0, TYP2 en 3
        // (0 plateau grave, 1 cloche, 2 plateau aigu).
        float eqFrequencyHz (std::uint8_t value) noexcept
        {
            return static_cast<float> (20.0 * std::pow (1000.0, std::min<int> (value, 127) / 127.0));
        }

        float eqGainDb (std::uint8_t value) noexcept
        {
            const float offset = static_cast<float> (std::min<int> (value, 127) - 64);
            return std::clamp (offset * (offset < 0.0f ? 24.0f / 64.0f : 24.0f / 63.0f), -18.0f, 18.0f);
        }

        float clampTo (model::ParamId id, float value) noexcept
        {
            const auto& info = model::paramInfo (id);
            return std::clamp (value, info.minValue, info.maxValue);
        }
    }

    const KnobTable* knobTableFor (std::uint8_t code) noexcept
    {
        switch (code)
        {
            case 5:  return &kSpatial;
            case 13: return &kDjEq;
            case 19: return &kComb;
            case 16: return &kPhaser;
            case 17: return &kFlanger;
            case 18: return &kChorus;
            case 24: return &kComp;
            default: return nullptr;
        }
    }

    void importKnobEffect (ImportContext& context, model::TrackSound& sound, int slot, std::uint8_t code,
                           const std::uint8_t* values, bool used)
    {
        const auto* table = knobTableFor (code);
        setFx (sound, slot, table->type);

        for (std::size_t i = 0; i < table->count; ++i)
        {
            const auto& entry = table->entries[i];
            sound.setParam (model::fxKnobParam (slot, entry.knob), knobFromByte (values[entry.source], entry.half, entry.centred));
        }

        context.report.ignore (table->type == fx::FxType::Spatial ? "spatializer: only the depth is kept"
                                                                   : "effect settings: approximate, adjust by ear",
                               used ? 1 : 0);
    }

    void importEq (ImportContext& context, model::TrackSound& sound, int slot, const std::uint8_t* values,
                   const std::uint8_t* setup, bool used)
    {
        using model::ParamId;
        bool taken[3] = { false, false, false }; // plateau grave, cloche, plateau aigu

        for (std::size_t band = 0; band < 2; ++band)
        {
            const auto type = setup[3 * band] == 0 ? 0 : (setup[3 * band] == 2 ? 2 : 1);
            const float gain = eqGainDb (values[3 * band + 1]);

            if (gain == 0.0f)
                continue; // bande à plat

            if (taken[type])
            {
                context.report.ignore ("EQ band of the same type as the other one", used ? 1 : 0);
                continue;
            }

            taken[type] = true;
            constexpr ParamId kFreq[3] = { ParamId::EqLowFreq, ParamId::EqMidFreq, ParamId::EqHighFreq };
            constexpr ParamId kGain[3] = { ParamId::EqLowGain, ParamId::EqMidGain, ParamId::EqHighGain };
            sound.setParam (kFreq[type], clampTo (kFreq[type], eqFrequencyHz (values[3 * band])));
            sound.setParam (kGain[type], gain);
        }

        if (slot == 0 && (taken[0] || taken[1] || taken[2])) // EQ choisi dans la liste de FX1
            sound.setParam (ParamId::Fx1Type, static_cast<float> (session::kFx1Eq));

        context.report.ignore ("EQ: frequencies, gains and bandwidths are approximate (Q not kept)",
                               used && (taken[0] || taken[1] || taken[2]) ? 1 : 0);
    }
}
