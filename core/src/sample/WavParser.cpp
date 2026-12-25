#include <decatrack/core/sample/AudioFileFormat.h>

#include "ParserHelpers.h"

namespace decatrack::sample
{
    namespace
    {
        constexpr std::uint16_t kFormatPcm = 1;
        constexpr std::uint16_t kFormatFloat = 3;
        constexpr std::uint16_t kFormatExtensible = 0xFFFE;

        // Interprète le chunk « fmt » (little-endian). Renvoie false et remplit error s'il est refusé.
        bool parseFormatChunk (const std::uint8_t* p, std::uint32_t size, AudioFileInfo& info)
        {
            if (size < 16)
                return fail (info, "fmt chunk too short");

            const auto formatTag = static_cast<std::uint16_t> (readLe (p, 2));
            auto sampleType = formatTag;
            info.numChannels = static_cast<int> (readLe (p + 2, 2));
            info.sampleRate = static_cast<double> (readLe (p + 4, 4));
            const auto blockAlign = static_cast<int> (readLe (p + 12, 2));
            info.bitsPerSample = static_cast<int> (readLe (p + 14, 2));

            if (formatTag == kFormatExtensible)
            {
                if (size < 40)
                    return fail (info, "extensible fmt chunk too short");

                sampleType = static_cast<std::uint16_t> (readLe (p + 24, 2));
            }

            info.bytesPerSample = (info.bitsPerSample + 7) / 8;

            if (sampleType == kFormatPcm && info.bytesPerSample >= 1 && info.bytesPerSample <= 4)
                info.encoding = info.bytesPerSample == 1 ? SampleEncoding::UnsignedInt : SampleEncoding::SignedInt;
            else if (sampleType == kFormatFloat && (info.bitsPerSample == 32 || info.bitsPerSample == 64))
                info.encoding = SampleEncoding::Float;
            else
                return fail (info, "unsupported WAV format (compressed or unknown sample size)");

            if (! checkChannelsAndRate (info))
                return false;

            info.bytesPerFrame = info.bytesPerSample * info.numChannels;

            if (blockAlign != info.bytesPerFrame)
                return fail (info, "inconsistent WAV header (frame alignment)");

            return true;
        }
    }

    AudioFileInfo parseWavFile (ByteSource& source)
    {
        AudioFileInfo info;
        info.type = AudioFileType::Wav;
        info.bigEndian = false;

        std::uint8_t header[12] {};

        if (! source.read (0, header, sizeof (header)) || ! isTag (header, "RIFF") || ! isTag (header + 8, "WAVE"))
        {
            fail (info, "not a WAV file");
            return info;
        }

        const auto fileSize = source.size();
        bool hasFormat = false;
        bool hasData = false;
        std::uint64_t dataSize = 0;
        std::uint64_t pos = 12;

        while (pos + 8 <= fileSize)
        {
            std::uint8_t chunk[8] {};

            if (! source.read (pos, chunk, sizeof (chunk)))
                break;

            const std::uint64_t size = readLe (chunk + 4, 4);
            const bool fits = size <= fileSize - pos - 8;

            if (! fits)
            {
                // Octets en trop après des chunks complets : tolérés. Un chunk utile tronqué : refusé.
                if (hasFormat && hasData && ! isTag (chunk, "data"))
                    break;

                fail (info, "truncated or corrupt WAV file");
                return info;
            }

            if (isTag (chunk, "fmt "))
            {
                std::uint8_t body[40] {};
                const auto toRead = size < sizeof (body) ? static_cast<std::size_t> (size) : sizeof (body);

                if (! source.read (pos + 8, body, toRead) || ! parseFormatChunk (body, static_cast<std::uint32_t> (size), info))
                {
                    if (info.error.empty())
                        fail (info, "chunk fmt illisible");

                    return info;
                }

                hasFormat = true;
            }
            else if (isTag (chunk, "data"))
            {
                info.dataOffset = pos + 8;
                dataSize = size;
                hasData = true;
            }

            pos += 8 + size + (size & 1);
        }

        if (! hasFormat || ! hasData)
        {
            fail (info, hasFormat ? "chunk data absent" : "chunk fmt absent");
            return info;
        }

        info.numFrames = static_cast<std::int64_t> (dataSize / static_cast<std::uint64_t> (info.bytesPerFrame));
        info.valid = true;
        return info;
    }
}
