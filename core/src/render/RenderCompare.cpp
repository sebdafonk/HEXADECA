#include <decatrack/core/render/RenderCompare.h>

#include <bit>
#include <cmath>

namespace decatrack::render
{
    namespace
    {
        constexpr std::uint64_t kFnvOffset = 0xcbf29ce484222325ull;
        constexpr std::uint64_t kFnvPrime = 0x100000001b3ull;

        void mix (std::uint64_t& hash, std::uint64_t value, int numBytes) noexcept
        {
            for (int i = 0; i < numBytes; ++i)
            {
                hash ^= (value >> (8 * i)) & 0xFF;
                hash *= kFnvPrime;
            }
        }
    }

    std::uint64_t fingerprint (std::span<const std::uint8_t> bytes) noexcept
    {
        auto hash = kFnvOffset;

        for (const auto b : bytes)
            mix (hash, b, 1);

        return hash;
    }

    std::uint64_t fingerprint (const MultiChannelBuffer& buffer) noexcept
    {
        auto hash = kFnvOffset;
        mix (hash, static_cast<std::uint64_t> (buffer.numChannels()), 4);
        mix (hash, static_cast<std::uint64_t> (buffer.numFrames()), 8);

        for (int c = 0; c < buffer.numChannels(); ++c)
        {
            const auto* samples = buffer.channel (c);

            for (std::int64_t i = 0; i < buffer.numFrames(); ++i)
                mix (hash, std::bit_cast<std::uint32_t> (samples[i]), 4);
        }

        return hash;
    }

    RenderDifference compareRenders (const MultiChannelBuffer& a, const MultiChannelBuffer& b) noexcept
    {
        RenderDifference result;
        result.sameShape = a.numChannels() == b.numChannels() && a.numFrames() == b.numFrames();

        const int channels = a.numChannels() < b.numChannels() ? a.numChannels() : b.numChannels();
        const auto frames = a.numFrames() < b.numFrames() ? a.numFrames() : b.numFrames();

        for (int c = 0; c < channels; ++c)
        {
            const auto* x = a.channel (c);
            const auto* y = b.channel (c);

            for (std::int64_t i = 0; i < frames; ++i)
            {
                if (std::bit_cast<std::uint32_t> (x[i]) == std::bit_cast<std::uint32_t> (y[i]))
                    continue;

                ++result.differingSamples;
                const double diff = std::abs (static_cast<double> (x[i]) - static_cast<double> (y[i]));

                // Un NaN d'un seul côté compte comme un écart infini.
                const double effective = diff == diff ? diff : HUGE_VAL;

                if (effective > result.maxAbsDifference || result.channel < 0)
                {
                    result.maxAbsDifference = effective;
                    result.channel = c;
                    result.frame = i;
                }
            }
        }

        result.identical = result.sameShape && result.differingSamples == 0;
        return result;
    }

    ChannelStats channelStats (const MultiChannelBuffer& buffer, int channel) noexcept
    {
        ChannelStats stats;

        if (channel < 0 || channel >= buffer.numChannels() || buffer.numFrames() == 0)
            return stats;

        const auto* samples = buffer.channel (channel);
        double sumSquares = 0.0;

        for (std::int64_t i = 0; i < buffer.numFrames(); ++i)
        {
            const float magnitude = std::abs (samples[i]);

            if (magnitude > stats.peak)
                stats.peak = magnitude;

            if (samples[i] != 0.0f && stats.firstNonZero < 0)
                stats.firstNonZero = i;

            sumSquares += static_cast<double> (samples[i]) * samples[i];
        }

        stats.rms = std::sqrt (sumSquares / static_cast<double> (buffer.numFrames()));
        return stats;
    }
}
