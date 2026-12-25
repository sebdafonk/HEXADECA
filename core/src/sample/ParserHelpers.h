#pragma once

// Outils internes des analyseurs WAV et AIFF (non installés).

#include <decatrack/core/sample/AudioFileFormat.h>

#include <cmath>
#include <cstring>

namespace decatrack::sample
{
    inline std::uint32_t readLe (const std::uint8_t* p, int numBytes) noexcept
    {
        std::uint32_t value = 0;

        for (int i = 0; i < numBytes; ++i)
            value |= static_cast<std::uint32_t> (p[i]) << (8 * i);

        return value;
    }

    inline std::uint32_t readBe (const std::uint8_t* p, int numBytes) noexcept
    {
        std::uint32_t value = 0;

        for (int i = 0; i < numBytes; ++i)
            value = (value << 8) | static_cast<std::uint32_t> (p[i]);

        return value;
    }

    inline bool isTag (const std::uint8_t* p, const char (&tag)[5]) noexcept
    {
        return std::memcmp (p, tag, 4) == 0;
    }

    // Marque l'en-tête comme refusé ; renvoie toujours false (pour « return fail (...) »).
    inline bool fail (AudioFileInfo& info, const char* reason)
    {
        info.valid = false;
        info.error = reason;
        return false;
    }

    inline bool checkChannelsAndRate (AudioFileInfo& info)
    {
        if (info.numChannels <= 0 || info.numChannels > kMaxFileChannels)
            return fail (info, "invalid channel count");

        if (! std::isfinite (info.sampleRate) || info.sampleRate < kMinFileSampleRate || info.sampleRate > kMaxFileSampleRate)
            return fail (info, "invalid sample rate");

        return true;
    }
}
