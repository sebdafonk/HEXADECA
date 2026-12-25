#include <decatrack/core/sample/AudioFileFormat.h>

#include "ParserHelpers.h"

#include <algorithm>
#include <bit>

namespace decatrack::sample
{
    namespace
    {
        std::uint64_t readWord (const std::uint8_t* p, int numBytes, bool bigEndian) noexcept
        {
            std::uint64_t value = 0;

            if (bigEndian)
            {
                for (int i = 0; i < numBytes; ++i)
                    value = (value << 8) | p[i];
            }
            else
            {
                for (int i = 0; i < numBytes; ++i)
                    value |= static_cast<std::uint64_t> (p[i]) << (8 * i);
            }

            return value;
        }

        // Parcourt les échantillons gardés et écrit convert (pointeur brut) dans dest.
        template <typename Convert>
        void convertLoop (const AudioFileInfo& info, const std::uint8_t* raw, std::int64_t numFrames,
                          float* const* dest, int numDest, Convert convert) noexcept
        {
            for (std::int64_t frame = 0; frame < numFrames; ++frame)
            {
                const auto* frameBytes = raw + frame * info.bytesPerFrame;

                for (int c = 0; c < numDest; ++c)
                    dest[c][frame] = convert (frameBytes + c * info.bytesPerSample);
            }
        }
    }

    AudioFileInfo parseAudioFile (ByteSource& source)
    {
        std::uint8_t header[12] {};

        if (! source.read (0, header, sizeof (header)))
        {
            AudioFileInfo info;
            fail (info, "file too short");
            return info;
        }

        if (isTag (header, "RIFF"))
            return parseWavFile (source);

        if (isTag (header, "FORM"))
            return parseAiffFile (source);

        AudioFileInfo info;
        fail (info, "unknown file format (WAV or AIFF expected)");
        return info;
    }

    void convertFrames (const AudioFileInfo& info, const std::uint8_t* raw, std::int64_t numFrames,
                        float* const* dest, int numDestChannels) noexcept
    {
        const int numDest = std::min (numDestChannels, info.numChannels);
        const int bytes = info.bytesPerSample;
        const bool bigEndian = info.bigEndian;

        if (info.encoding == SampleEncoding::Float)
        {
            if (bytes == 4)
                convertLoop (info, raw, numFrames, dest, numDest, [bigEndian] (const std::uint8_t* p) noexcept
                {
                    return std::bit_cast<float> (static_cast<std::uint32_t> (readWord (p, 4, bigEndian)));
                });
            else
                convertLoop (info, raw, numFrames, dest, numDest, [bigEndian] (const std::uint8_t* p) noexcept
                {
                    return static_cast<float> (std::bit_cast<double> (readWord (p, 8, bigEndian)));
                });

            return;
        }

        // Entiers : extension du signe depuis la taille du conteneur, puis valeur / (2^(n-1) - 1).
        const int shift = 64 - 8 * bytes;
        const double scale = 1.0 / static_cast<double> ((std::int64_t { 1 } << (8 * bytes - 1)) - 1);
        const std::int64_t offset = info.encoding == SampleEncoding::UnsignedInt ? (std::int64_t { 1 } << (8 * bytes - 1)) : 0;

        convertLoop (info, raw, numFrames, dest, numDest, [=] (const std::uint8_t* p) noexcept
        {
            const auto word = readWord (p, bytes, bigEndian);
            std::int64_t value = 0;

            if (offset != 0)
                value = static_cast<std::int64_t> (word) - offset;
            else
                value = static_cast<std::int64_t> (word << shift) >> shift;

            return static_cast<float> (static_cast<double> (value) * scale);
        });
    }

    bool readFrames (ByteSource& source, const AudioFileInfo& info, std::int64_t startFrame, std::int64_t numFrames,
                     float* const* dest, int numDestChannels, std::vector<std::uint8_t>& scratch)
    {
        if (! info.valid || startFrame < 0 || numFrames < 0 || startFrame + numFrames > info.numFrames)
            return false;

        const auto numBytes = static_cast<std::size_t> (numFrames) * static_cast<std::size_t> (info.bytesPerFrame);

        if (scratch.size() < numBytes)
            scratch.resize (numBytes);

        const auto offset = info.dataOffset + static_cast<std::uint64_t> (startFrame) * static_cast<std::uint64_t> (info.bytesPerFrame);

        if (! source.read (offset, scratch.data(), numBytes))
            return false;

        convertFrames (info, scratch.data(), numFrames, dest, numDestChannels);
        return true;
    }

    AudioFileInfo decodeAudioFile (ByteSource& source, render::MultiChannelBuffer& out, bool keepAllChannels)
    {
        auto info = parseAudioFile (source);

        if (! info.valid)
            return info;

        const int numKept = keepAllChannels ? info.numChannels : info.numChannelsKept();
        out.setSize (numKept, info.numFrames);

        // Lecture par morceaux : pas de copie intégrale du fichier en mémoire.
        constexpr std::int64_t kChunkFrames = 65536;
        std::vector<std::uint8_t> scratch;
        std::vector<float*> dest (static_cast<std::size_t> (numKept));

        for (std::int64_t start = 0; start < info.numFrames; start += kChunkFrames)
        {
            const auto count = std::min (kChunkFrames, info.numFrames - start);

            for (int c = 0; c < numKept; ++c)
                dest[static_cast<std::size_t> (c)] = out.channel (c) + start;

            if (! readFrames (source, info, start, count, dest.data(), numKept, scratch))
            {
                out.setSize (0, 0);
                fail (info, "file read error");
                return info;
            }
        }

        return info;
    }
}
