#pragma once

#include "AudioBuffer.h"

#include <cstdint>
#include <span>

namespace decatrack::render
{
    // Outils de non-régression : empreinte d'un rendu et écart entre deux rendus.

    // FNV-1a 64 bits sur des octets.
    std::uint64_t fingerprint (std::span<const std::uint8_t> bytes) noexcept;

    // Empreinte d'un tampon : dimensions puis motif binaire exact de chaque échantillon, canal
    // par canal. Deux tampons ont la même empreinte s'ils sont identiques bit à bit (0.0 et -0.0
    // sont donc différents : un rendu déterministe doit les reproduire aussi).
    std::uint64_t fingerprint (const MultiChannelBuffer& buffer) noexcept;

    struct RenderDifference
    {
        bool sameShape = false;      // même nombre de canaux et d'échantillons
        bool identical = false;      // identiques bit à bit
        double maxAbsDifference = 0; // écart maximal sur la partie commune
        int channel = -1;            // où il se trouve (-1 si aucun écart)
        std::int64_t frame = -1;
        std::int64_t differingSamples = 0;

        bool within (double tolerance) const noexcept { return sameShape && maxAbsDifference <= tolerance; }
    };

    RenderDifference compareRenders (const MultiChannelBuffer& a, const MultiChannelBuffer& b) noexcept;

    // Crête et énergie d'un canal (utile pour vérifier qu'un bus est muet ou actif).
    struct ChannelStats
    {
        float peak = 0.0f;
        double rms = 0.0;
        std::int64_t firstNonZero = -1; // premier échantillon non nul, -1 si silence
    };

    ChannelStats channelStats (const MultiChannelBuffer& buffer, int channel) noexcept;
}
