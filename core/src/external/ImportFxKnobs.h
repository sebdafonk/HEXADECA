#pragma once

// Interne à l'import : réglages des effets de la machine qui ont un équivalent dans DecaTrack
// (chorus, flanger, phaser, comp, spatializer, EQ), page principale et verrous (ImportFxKnobs.cpp).
// Les courbes de la machine sont inconnues : positions reprises telles quelles, valeurs approchées.

#include <decatrack/core/fx/FxKnobs.h>
#include <decatrack/core/model/Params.h>

#include <array>
#include <cstddef>
#include <cstdint>

namespace decatrack::external
{
    inline constexpr std::size_t kLockFxBase = 18; // premier réglage de l'effet 1 dans un verrou (6 par effet)

    // Lo-Fi de la machine (DIST, -, AMF, SRR, BRR, AMD) : les réglages qui ont un équivalent.
    struct LofiKnob { std::size_t source; int knob; };
    inline constexpr std::array<LofiKnob, 3> kLofiKnobs { { { 0, 2 }, { 3, 1 }, { 4, 0 } } }; // DRIV, SRAT, BITS

    // Un réglage de la machine (octet de la page principale) -> un réglage A..F de DecaTrack.
    // half : réglage de la machine toujours positif posé sur la moitié haute d'un réglage bipolaire.
    struct KnobEntry
    {
        std::uint8_t source;
        int knob;
        bool half;
        bool centred = false; // 64 sur la machine = milieu exact (gain d'une bande à 0 dB)
    };

    struct KnobTable
    {
        fx::FxType type;
        std::array<KnobEntry, 6> entries;
        std::size_t count;
    };

    // nullptr : cet effet de la machine n'a pas de table (autre traitement ou non repris).
    const KnobTable* knobTableFor (std::uint8_t code) noexcept;

    inline float knobFromByte (std::uint8_t value, bool half, bool centred = false) noexcept
    {
        if (centred)
        {
            const int byte = value > 127 ? 127 : value;
            return byte <= 64 ? static_cast<float> (byte) / 128.0f : 0.5f + static_cast<float> (byte - 64) / 126.0f;
        }

        const float unit = static_cast<float> (value > 127 ? 127 : value) / 127.0f;
        return half ? 0.5f + 0.5f * unit : unit;
    }

    // Verrous (pas ou scène) des effets d'une piste de ce type : set (paramètre, valeur).
    // codes : effet de chaque slot. Rend le nombre de verrous repris.
    template <typename Set>
    int importKnobLocks (const std::uint8_t* locks, const std::array<std::uint8_t, 2>& codes, Set&& set)
    {
        int count = 0;

        for (int slot = 0; slot < 2; ++slot)
            if (const auto* table = knobTableFor (codes[static_cast<std::size_t> (slot)]))
                for (std::size_t i = 0; i < table->count; ++i)
                {
                    const auto& entry = table->entries[i];

                    if (const auto value = locks[kLockFxBase + 6 * static_cast<std::size_t> (slot) + entry.source]; value != 0xff)
                    {
                        set (model::fxKnobParam (slot, entry.knob), knobFromByte (value, entry.half, entry.centred));
                        ++count;
                    }
                }

        return count;
    }
}
