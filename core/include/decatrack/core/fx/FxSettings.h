#pragma once

#include "../model/Params.h"

#include <array>

namespace decatrack::fx
{
    // Réglages du filtre, de l'EQ (module 2.4) et des effets (module 2.6) d'une piste, tirés des paramètres de la part et des
    // p-locks (voir render::SamplerProcessor::fxParams). Valeurs par défaut = celles du modèle :
    // filtre Off, EQ à 0 dB, c'est-à-dire aucun traitement (le signal passe bit à bit).

    // Même ordre que model::ParamId::FilterType.
    enum class FilterType
    {
        Off = 0,
        LowPass = 1,
        BandPass = 2, // gain de 1 au centre, quelle que soit la résonance
        HighPass = 3,
        Notch = 4,
    };

    inline constexpr int kNumFilterTypes = 5;

    struct FilterSettings
    {
        FilterType type = FilterType::Off;
        double cutoffHz = 20000.0;
        double resonance = 0.0;   // 0 (Q 0.707, sans bosse) .. 1 (Q 20)
        double envDepth = 0.0;    // octaves au sommet de l'enveloppe (négatif : vers le bas)
        double envAttackMs = 0.0; // enveloppe AD, relancée à chaque note
        double envDecayMs = 300.0;

        bool operator== (const FilterSettings&) const = default;
    };

    // Bandes de l'EQ : plateau grave, cloche médium, plateau aigu.
    inline constexpr int kNumEqBands = 3;

    struct EqBand
    {
        double frequency = 1000.0;
        double gainDb = 0.0;

        bool operator== (const EqBand&) const = default;
    };

    struct EqSettings
    {
        std::array<EqBand, kNumEqBands> bands { { { 100.0, 0.0 }, { 1000.0, 0.0 }, { 8000.0, 0.0 } } };

        bool operator== (const EqSettings&) const = default;
    };

    // Effets (module 2.6) : kNumFxSlots slots en série après le filtre et l'EQ. Même ordre que
    // model::ParamId::Fx1Type (valeurs écrites dans les fichiers : ne pas renuméroter).
    enum class FxType
    {
        Off = 0,
        Delay = 1,
        Reverb = 2,
        Chorus = 3,
        Phaser = 4,
        Flanger = 5,
        Comp = 6,
        Lofi = 7,
        Spatial = 8,
        // 9 et 10 : FILTER et EQ de la liste de FX1, sans effet de slot (session/FxMapping.h).
        DjEq = 11,
        Comb = 12,
    };

    inline constexpr int kFxFilterValue = 9, kFxEqValue = 10;
    inline constexpr int kNumFxTypes = 13; // valeurs 0..12, les deux ci-dessus comprises

    constexpr bool isFxTypeValue (int value) noexcept
    {
        return value >= 0 && value < kNumFxTypes && value != kFxFilterValue && value != kFxEqValue;
    }
    inline constexpr int kNumFxSlots = model::kNumFxSlots;
    inline constexpr int kFxKnobs = model::kFxKnobs;

    // Réglages A..F d'un slot, 0..1 ; leur sens dépend du type (voir FxKnobs.h).
    using FxKnobValues = std::array<double, kFxKnobs>;

    struct FxSlotSettings
    {
        FxType type = FxType::Off;
        FxKnobValues knobs { 0.5, 0.5, 0.5, 0.5, 0.5, 0.5 };

        bool operator== (const FxSlotSettings&) const = default;
    };

    // Modulation par les LFO de la piste (module 2.5), ajoutée aux réglages : octaves sur la coupure,
    // résonance, octaves sur la profondeur d'enveloppe, dB sur le gain de chaque bande d'EQ ; module
    // 2.6 : décalage de chaque réglage A..F des slots d'effet (résultat borné à 0..1).
    struct FxModulation
    {
        double cutoffOctaves = 0.0;
        double resonance = 0.0;
        double envDepth = 0.0;
        std::array<double, kNumEqBands> eqGainDb {};
        std::array<FxKnobValues, kNumFxSlots> slotKnobs {};
    };

    // Bornes des gains d'EQ, modulation comprise.
    inline constexpr double kMaxEqGainDb = 18.0;

    struct TrackFxParams
    {
        FilterSettings filter;
        EqSettings eq;
        std::array<FxSlotSettings, kNumFxSlots> slots {};
        bool freeze = false; // delays gelés par un p-lock ou une scène
        double delaySend = 1.0; // entrée des delays, 0..1
        double reverbSend = 1.0; // entrée des reverbs, 0..1
        double highCutHz = 20000.0; // second filtre, passe-bas ; 20000 : absent

        bool operator== (const TrackFxParams&) const = default;
    };
}
