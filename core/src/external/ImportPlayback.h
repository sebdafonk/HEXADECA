#pragma once

// Interne à l'import : réglages de lecture d'une piste (page SETUP : LOOP, SLIC, LEN, RATE, TSTR) et
// STRT / LEN hors mode SLICE (début et longueur linéaires dans le sample).

#include <decatrack/core/external/SetImport.h>
#include <decatrack/core/model/Params.h>

#include <algorithm>
#include <cstdint>

namespace decatrack::external
{
    // Octets de la page SETUP de lecture (6 par machine) : LOOP, SLIC, LEN, RATE, TSTR, TSNS.
    // LOOP : 0 OFF, 1 AUTO, 2 ON, 3 PINGPONG ; TSTR : 0 OFF, 1 AUTO, 2 NORMAL, 3 BEAT (comme sur
    // la machine : AUTO est la valeur de départ, 1). Vérifié sur 576 banks : les valeurs vues vont de
    // 0 à 3 (LOOP à 0 sur les pistes en mode SLICE surtout) ; le sens de 2 et 3 est supposé.
    struct PlaybackSetup
    {
        int loop = -1;            // -1 AUTO (le sample décide), 0 OFF, 1 ON
        bool pingPong = false;    // LOOP PINGPONG : joué en boucle avant
        float stretch = 3.0f;     // valeur de Stretch (3 = AUTO)
        bool rateTime = false;    // RATE agit sur la durée seule (RMOD = TIME)
        bool slice = false;       // SLIC : STRT choisit une slice
        bool lenOn = false;       // LEN actif (TIME hors mode SLICE ; en mode SLICE : longueur)

        // Valeur de Loop : celle de la piste si elle force la boucle, sinon celle que le sample demande.
        float loopFor (float automatic) const noexcept
        {
            return loop < 0 ? automatic : static_cast<float> (loop);
        }

        // STRT et LEN sont linéaires (début et longueur dans le sample) hors mode SLICE.
        // En mode SLICE, LEN réglé sur SLIC (octet 0, supposé) : LEN compte des slices.
        bool lengthInSlices() const noexcept { return slice && ! lenOn; }

        bool linearStart() const noexcept { return ! slice; }
        bool linearLength() const noexcept { return ! slice && lenOn; }
    };

    inline PlaybackSetup readPlaybackSetup (const std::uint8_t* setup) noexcept
    {
        PlaybackSetup out;

        switch (setup[0])
        {
            case 0: out.loop = 0; break;
            case 2: out.loop = 1; break;
            case 3: out.loop = 1; out.pingPong = true; break;
            default: break;
        }

        out.slice = setup[1] != 0;
        out.lenOn = setup[2] != 0;
        out.rateTime = setup[3] == 1;

        switch (setup[4])
        {
            case 0: out.stretch = 0.0f; break; // OFF
            case 2: out.stretch = 1.0f; break; // NORMAL
            case 3: out.stretch = 2.0f; break; // BEAT
            default: break;
        }

        return out;
    }

    // STRT et LEN : 0..127 -> 0..1. LEN ne descend pas sous 1 / 127 (une longueur nulle ne joue rien).
    inline float startFromByte (std::uint8_t value) noexcept { return static_cast<float> (std::min<int> (value, 127)) / 127.0f; }
    inline float lengthFromByte (std::uint8_t value) noexcept { return static_cast<float> (std::clamp<int> (value, 1, 127)) / 127.0f; }

    // LEN en mode SLIC, codé comme STRT (deux par slice) : 0 -> 1 slice, 2 -> 2 slices (supposé).
    inline float sliceCountFromByte (std::uint8_t value) noexcept
    {
        return static_cast<float> (std::min<int> (value, 127) / 2 + 1);
    }

    // Verrous STRT et LEN d'un pas ou d'une scène, hors mode SLICE : set (paramètre, valeur).
    // Rend le nombre de verrous repris.
    template <typename Set>
    int importRangeLocks (const std::uint8_t* locks, const PlaybackSetup& setup, Set&& set)
    {
        int count = 0;

        if (setup.linearStart() && locks[1] != 0xff)
        {
            set (model::ParamId::Start, startFromByte (locks[1]));
            ++count;
        }

        if (setup.linearLength() && locks[2] != 0xff)
        {
            set (model::ParamId::Length, lengthFromByte (locks[2]));
            ++count;
        }

        return count;
    }
}
