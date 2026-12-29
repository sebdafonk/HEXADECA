#pragma once

// Interne à l'export : conversions des valeurs DecaTrack vers les octets de la machine, inverses de
// celles de l'import (ImportContext.h, ImportAmp.cpp, ImportTone.cpp, ImportDelay.cpp). Les courbes
// de la machine ne sont pas connues : ce que l'import suppose, l'export le suppose aussi.

#include <decatrack/core/model/Params.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace decatrack::external
{
    inline std::uint8_t byteOf (double value, int low = 0, int high = 127) noexcept
    {
        if (! (value > low)) // NaN compris
            return static_cast<std::uint8_t> (low);

        return static_cast<std::uint8_t> (value >= high ? high : std::lround (value));
    }

    inline std::uint8_t unitByte (float value) noexcept { return byteOf (value * 127.0); }
    // PTCH : 64 = 0 demi-ton, 5 pas par demi-ton (+- 12).
    inline std::uint8_t pitchByte (float semitones) noexcept { return byteOf (semitones * 5.0 + 64.0, 4, 124); }
    // RATE et BAL : 0 = -1, 64 = 0, 127 = +1.
    inline std::uint8_t bipolarByte (float value) noexcept { return byteOf (64.0 + value * (value < 0.0f ? 64.0 : 63.0)); }
    inline std::uint8_t retrigTimeByte (float steps) noexcept { return byteOf (steps * 80.0 - 1.0); }

    // ATK et REL : (v / 127)^2 x 10 s.
    inline std::uint8_t timeByte (float ms) noexcept { return byteOf (127.0 * std::sqrt (std::max (0.0f, ms) / 10000.0)); }

    // VOL : 0 = silence, 64 = 0 dB, 127 = +12 dB, loi au carré sous 64.
    inline std::uint8_t ampVolumeByte (float db) noexcept
    {
        if (db >= 0.0f)
            return byteOf (64.0 + db * 63.0 / 12.0);

        return byteOf (64.0 * std::pow (10.0, db / 40.0));
    }

    // LEVEL d'une piste : 108 = 0 dB du mixeur, loi au carré.
    inline constexpr float kMaxLevelDb = 2.8155f; // LEVEL 127

    inline std::uint8_t levelByte (float db) noexcept
    {
        return db <= -70.0f ? std::uint8_t { 0 } : byteOf (108.0 * std::pow (10.0, db / 40.0));
    }

    // Coupure : 0 = 20 Hz, 127 = 20 kHz (exponentiel).
    inline std::uint8_t cutoffByte (float hz) noexcept
    {
        return byteOf (127.0 * std::log10 (std::max (20.0f, hz) / 20.0) / 3.0);
    }

    // Gain d'une bande d'EQ : 64 = 0 dB, +- 24 dB.
    inline std::uint8_t eqGainByte (float db) noexcept { return byteOf (64.0 + db * (db < 0.0f ? 64.0 : 63.0) / 24.0); }

    // Volume d'une entrée ou d'un bus, 0..1 (0,5 = 0 dB, model::inputGainFromUnit) -> 0..127.
    inline std::uint8_t inputByte (float unit) noexcept
    {
        return unit <= 0.5f ? byteOf (unit * 128.0) : byteOf (64.0 + (unit - 0.5) * 126.0);
    }

    // Inverse de model::inputGainFromUnit.
    inline float unitFromGain (float gain) noexcept
    {
        if (! (gain > 0.0f))
            return 0.0f;

        if (gain <= 1.0f)
            return std::sqrt (gain) / 2.0f;

        return std::min (1.0f, 0.5f + (gain - 1.0f) / (2.0f * (model::kInputGainMax - 1.0f)));
    }

    inline std::uint8_t busByte (float db) noexcept
    {
        return db <= -70.0f ? std::uint8_t { 0 } : inputByte (unitFromGain (static_cast<float> (std::pow (10.0, db / 20.0))));
    }

    // Choix d'entrée : paire (0 : A B, 1 : C D) et rang 1..4 (stéréo, gauche, droite, somme) ; 0 : aucune.
    struct InputChoice { int pair = 0; std::uint8_t value = 0; };

    inline InputChoice inputChoice (float source) noexcept
    {
        using model::InputSource;

        switch (static_cast<InputSource> (static_cast<int> (source + 0.5f)))
        {
            case InputSource::Stereo:   return { 0, 1 };
            case InputSource::A:        return { 0, 2 };
            case InputSource::B:        return { 0, 3 };
            case InputSource::Sum:      return { 0, 4 };
            case InputSource::StereoCD: return { 1, 1 };
            case InputSource::C:        return { 1, 2 };
            case InputSource::D:        return { 1, 3 };
            case InputSource::SumCD:    return { 1, 4 };
            case InputSource::None:     break;
        }

        return {};
    }
}
