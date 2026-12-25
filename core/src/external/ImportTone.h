#pragma once

// Interne à l'import : filtre, reverb et LFO d'une piste source (ImportTone.cpp, ImportLfo.cpp).
// Codage des octets : docs/etudes/import-priorite1.md.

#include <decatrack/core/external/SetImport.h>
#include <decatrack/core/mod/Lfo.h>
#include <decatrack/core/model/Params.h>
#include <decatrack/core/model/Part.h>

#include <array>
#include <cstdint>
#include <utility>

namespace decatrack::external
{
    inline constexpr std::uint8_t kFilterType = 4, kPlateType = 20, kSpringType = 21, kDarkType = 22;

    constexpr bool isReverbType (std::uint8_t code) noexcept
    {
        return code == kPlateType || code == kSpringType || code == kDarkType;
    }

    // Filtre de la piste source (un seul repris) : BASE pose un passe-haut, BASE + WIDTH un passe-bas.
    struct FilterInfo
    {
        int slot = -1; // effet de la piste qui est un filtre
        bool highPass = false, lowPass = false;
        std::uint8_t base = 0, width = 127;
    };

    // Reverbs de la piste (bit = slot) reprises, et celles dont MIX est un envoi (MIXF = SEND).
    struct ReverbInfo
    {
        unsigned imported = 0, send = 0;
    };

    struct LfoInfo
    {
        bool imported = false;
        mod::LfoDest dest = mod::LfoDest::Off;
        float depthPerStep = 0.0f; // profondeur DecaTrack d'une unité de DEP
        int shift = 0;             // SPD divisé par 2^shift, multiplicateur décalé d'autant
        int mult = 0;
    };

    struct TrackTone
    {
        FilterInfo filter;
        ReverbInfo reverb;
        std::array<LfoInfo, model::kNumLfos> lfos {};
    };

    // Verrous d'un pas ou d'une scène convertis en réglages DecaTrack ; consumed : octets repris.
    struct ToneLocks
    {
        std::array<std::pair<model::ParamId, float>, 24> items {};
        int count = 0, consumed = 0, reverb = 0;

        void add (model::ParamId id, float value) noexcept
        {
            if (count < static_cast<int> (items.size()))
                items[static_cast<std::size_t> (count++)] = { id, value };
        }
    };

    // Coupure d'une position 0..127 de la machine (courbe supposée : 20 Hz .. 20 kHz).
    float cutoffHz (int value) noexcept;

    // values, setup : page principale (BASE, WIDTH, Q, DEPTH, ATK, DEC) et SETUP (HP, LP, ENV, HOLD, Q,
    // DIST) du filtre. filter : déjà rempli (slot, positions, bandes utiles).
    void importFilter (ImportReport& report, model::TrackSound& sound, const FilterInfo& filter,
                       const std::uint8_t* values, const std::uint8_t* setup, bool used);

    // values : TIME, -, -, HP, LP, MIX ; setup : A, BAL, MONO, -, -, MIXF. dosed : un verrou monte MIX.
    void importReverb (ImportReport& report, model::TrackSound& sound, int slot, std::uint8_t code,
                       const std::uint8_t* values, const std::uint8_t* setup, bool used, bool dosed, ReverbInfo& reverb);

    // Verrous des réglages de lecture du LFO, du filtre et des reverbs (bloc de 32 octets).
    ToneLocks toneLocks (const std::uint8_t* locks, const TrackTone& tone) noexcept;

    // ImportLfo.cpp. main : SPD1..3, DEP1..3 ; setup : le bloc SETUP de la piste (30 octets) ;
    // effects : codes des deux effets ; locked : verrous de DEP posés quelque part (bit = LFO).
    void importLfos (ImportReport& report, model::TrackSound& sound, TrackTone& tone, const std::uint8_t* main,
                     const std::uint8_t* setup, const std::array<std::uint8_t, 2>& effects, bool sliceMode,
                     unsigned locked, bool used);
}
