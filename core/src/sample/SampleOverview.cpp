#include <decatrack/core/sample/SampleOverview.h>

#include <decatrack/core/sample/AudioFileFormat.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace decatrack::sample
{
    std::vector<float> computeOverview (const render::MultiChannelBuffer& audio, int columns)
    {
        return computeOverviewRange (audio, 0, audio.numFrames(), columns);
    }

    std::vector<float> computeFileOverview (const std::filesystem::path& file, int columns)
    {
        constexpr std::int64_t kChunkFrames = 65536;

        FileByteSource source (file);

        if (! source.isOpen() || columns <= 0)
            return {};

        const auto info = parseAudioFile (source);

        if (! info.valid || info.numFrames <= 0)
            return {};

        const int channels = info.numChannelsKept();
        render::MultiChannelBuffer chunk (channels, kChunkFrames);
        std::vector<float*> pointers (static_cast<std::size_t> (channels));

        for (int c = 0; c < channels; ++c)
            pointers[static_cast<std::size_t> (c)] = chunk.channel (c);

        std::vector<std::uint8_t> scratch;
        std::vector<float> peaks (static_cast<std::size_t> (columns), 0.0f);

        for (int column = 0; column < columns; ++column)
        {
            // Mêmes tranches que computeOverviewRange.
            const auto begin = info.numFrames * column / columns;
            const auto end = std::min (info.numFrames, std::max (begin + 1, info.numFrames * (column + 1) / columns));
            float peak = 0.0f;

            for (auto position = begin; position < end; position += kChunkFrames)
            {
                const auto length = std::min (end - position, kChunkFrames);

                if (! readFrames (source, info, position, length, pointers.data(), channels, scratch))
                    return {};

                for (int c = 0; c < channels; ++c)
                    for (std::int64_t i = 0; i < length; ++i)
                        peak = std::max (peak, std::abs (chunk.channel (c)[i]));
            }

            peaks[static_cast<std::size_t> (column)] = std::min (peak, 1.0f);
        }

        return peaks;
    }

    std::vector<float> computeOverviewRange (const render::MultiChannelBuffer& audio, std::int64_t first,
                                             std::int64_t last, int columns, int channel)
    {
        first = std::clamp<std::int64_t> (first, 0, audio.numFrames());
        last = std::clamp<std::int64_t> (last, first, audio.numFrames());
        const std::int64_t frames = last - first;

        if (frames <= 0 || columns <= 0 || audio.numChannels() <= 0)
            return {};

        std::vector<float> peaks (static_cast<std::size_t> (columns), 0.0f);

        for (int column = 0; column < columns; ++column)
        {
            // Tranche [begin, end) : colonne * frames / columns, arrondi vers le bas.
            const auto begin = first + frames * column / columns;
            const auto end = std::max (begin + 1, first + frames * (column + 1) / columns);
            float peak = 0.0f;

            for (int c = 0; c < audio.numChannels(); ++c)
            {
                if (channel >= 0 && channel < audio.numChannels() && c != channel)
                    continue;

                const float* data = audio.channel (c);

                for (auto i = begin; i < end && i < last; ++i)
                    peak = std::max (peak, std::abs (data[i]));
            }

            peaks[static_cast<std::size_t> (column)] = std::min (peak, 1.0f);
        }

        return peaks;
    }
}
