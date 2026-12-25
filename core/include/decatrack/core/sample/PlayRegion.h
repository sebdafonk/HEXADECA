#pragma once

#include <cstdint>
#include <limits>

namespace decatrack::sample
{
    // Trames d'un fichier lues à la suite, dans un seul sens.
    struct FrameRun
    {
        std::int64_t first = 0;  // trame du fichier jouée en premier
        std::int64_t count = 0;
        bool backwards = false;  // ensuite first - 1, first - 2... (sinon first + 1...)
    };

    // Zone d'un sample jouée par une note, parcourue dans un index « virtuel » v = 0, 1, 2... déroulé à
    // travers les boucles. Les voix Flex et les flux Static lisent la même chose (module 2e).
    struct PlayRegion
    {
        std::int64_t first = 0;      // début de la zone dans le fichier
        std::int64_t length = 0;
        std::int64_t loopOffset = 0; // début de la boucle dans la zone
        bool loop = false;
        bool reversed = false;       // la zone est lue de la fin vers le début
        bool pingPong = false;       // aller-retour entre la fin de la zone et le point de boucle

        // Premier index après le son (avec une boucle : jamais atteint). length > loopOffset.
        std::int64_t end() const noexcept { return loop ? std::numeric_limits<std::int64_t>::max() : length; }

        // Position dans la zone, comptée dans le sens de lecture.
        std::int64_t zoneFrame (std::int64_t v) const noexcept
        {
            if (! loop || v < length)
                return v;

            if (pingPong) // de la fin au point de boucle, puis de nouveau vers l'avant
            {
                const auto span = length - loopOffset, p = (v - length) % (2 * span);
                return p < span ? length - 1 - p : loopOffset + (p - span);
            }

            return loopOffset + (v - length) % (length - loopOffset); // sans point : v % length
        }

        // Trajet retour d'un aller-retour : la zone est parcourue à contresens.
        bool returning (std::int64_t v) const noexcept
        {
            return loop && pingPong && v >= length && (v - length) % (2 * (length - loopOffset)) < length - loopOffset;
        }

        bool readsBackwards (std::int64_t v) const noexcept { return reversed != returning (v); }

        std::int64_t fileFrame (std::int64_t v) const noexcept
        {
            const auto inZone = zoneFrame (v);
            return first + (reversed ? length - 1 - inZone : inZone);
        }

        // Trames du fichier contiguës à partir de v (0 <= v < end()), jusqu'au prochain saut.
        FrameRun run (std::int64_t v) const noexcept
        {
            const auto z = zoneFrame (v);
            const auto count = returning (v) ? z - loopOffset + 1 : length - z;
            return { fileFrame (v), count, readsBackwards (v) };
        }
    };
}
