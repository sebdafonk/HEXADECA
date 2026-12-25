#pragma once

#include <bit>
#include <cstdint>

namespace decatrack::voice
{
    // Tête de lecture d'une piste, pour l'écran : sample joué, position et sens. Tient dans un mot
    // de 64 bits (pack), échangé entre l'audio et l'interface par un atomique.
    struct Playhead
    {
        bool active = false;
        bool streamed = false;   // slot Static (sinon Flex, enregistreurs compris)
        bool backwards = false;  // vers le début du fichier (RATE négatif, slice à l'envers, aller-retour)
        int slot = -1;
        float position = 0.0f;   // 0..1 du fichier

        constexpr std::uint64_t pack() const noexcept
        {
            if (! active)
                return 0;

            return static_cast<std::uint64_t> (std::bit_cast<std::uint32_t> (position))
                   | static_cast<std::uint64_t> (slot & 0xffff) << 32
                   | std::uint64_t { streamed } << 48 | std::uint64_t { backwards } << 49 | std::uint64_t { 1 } << 50;
        }

        static constexpr Playhead unpack (std::uint64_t word) noexcept
        {
            if ((word >> 50 & 1) == 0)
                return {};

            return { true, (word >> 48 & 1) != 0, (word >> 49 & 1) != 0, static_cast<int> (word >> 32 & 0xffff),
                     std::bit_cast<float> (static_cast<std::uint32_t> (word)) };
        }

        constexpr bool operator== (const Playhead&) const = default;
    };
}
