#include <decatrack/core/sample/AudioFileFormat.h>

#include "ParserHelpers.h"

namespace decatrack::sample
{
    double readExtended80 (const std::uint8_t* bytes) noexcept
    {
        const bool negative = (bytes[0] & 0x80) != 0;
        const int exponent = static_cast<int> (((bytes[0] & 0x7F) << 8) | bytes[1]);

        std::uint64_t mantissa = 0;

        for (int i = 0; i < 8; ++i)
            mantissa = (mantissa << 8) | bytes[2 + i];

        if (exponent == 0x7FFF)
            return 0.0; // infini ou NaN : refusé par l'appelant

        if (mantissa == 0)
            return 0.0;

        // Mantisse à bit entier explicite : valeur = mantisse * 2^(exposant - 16383 - 63).
        const double value = std::ldexp (static_cast<double> (mantissa), exponent - 16383 - 63);
        return negative ? -value : value;
    }

    namespace
    {
        // Applique le type de compression AIFF-C. Renvoie false et remplit error si non géré.
        bool applyCompression (const std::uint8_t* type, AudioFileInfo& info)
        {
            info.bigEndian = true;
            info.encoding = SampleEncoding::SignedInt;

            if (isTag (type, "NONE") || isTag (type, "twos"))
                return true;

            if (isTag (type, "sowt"))
            {
                info.bigEndian = false;
                return true;
            }

            if (isTag (type, "raw ") && info.bitsPerSample == 8)
            {
                info.encoding = SampleEncoding::UnsignedInt;
                return true;
            }

            if (isTag (type, "in24") || isTag (type, "in32"))
            {
                info.bitsPerSample = isTag (type, "in24") ? 24 : 32;
                return true;
            }

            if (isTag (type, "fl32") || isTag (type, "FL32") || isTag (type, "fl64") || isTag (type, "FL64"))
            {
                info.encoding = SampleEncoding::Float;
                info.bitsPerSample = (type[2] == '3') ? 32 : 64;
                return true;
            }

            return fail (info, "unsupported AIFF-C compression");
        }

        bool parseCommonChunk (const std::uint8_t* p, std::uint64_t size, AudioFileInfo& info)
        {
            const bool isAifc = info.type == AudioFileType::Aifc;

            if (size < (isAifc ? 22u : 18u))
                return fail (info, "COMM chunk too short");

            info.numChannels = static_cast<int> (readBe (p, 2));
            info.numFrames = static_cast<std::int64_t> (readBe (p + 2, 4));
            info.bitsPerSample = static_cast<int> (readBe (p + 6, 2));
            info.sampleRate = readExtended80 (p + 8);
            info.bigEndian = true;
            info.encoding = SampleEncoding::SignedInt;

            if (isAifc && ! applyCompression (p + 18, info))
                return false;

            if (info.encoding != SampleEncoding::Float && (info.bitsPerSample < 1 || info.bitsPerSample > 32))
                return fail (info, "invalid AIFF sample size");

            if (! checkChannelsAndRate (info))
                return false;

            info.bytesPerSample = (info.bitsPerSample + 7) / 8;
            info.bytesPerFrame = info.bytesPerSample * info.numChannels;
            return true;
        }
    }

    AudioFileInfo parseAiffFile (ByteSource& source)
    {
        AudioFileInfo info;
        std::uint8_t header[12] {};

        if (! source.read (0, header, sizeof (header)) || ! isTag (header, "FORM")
            || ! (isTag (header + 8, "AIFF") || isTag (header + 8, "AIFC")))
        {
            fail (info, "not an AIFF file");
            return info;
        }

        info.type = isTag (header + 8, "AIFC") ? AudioFileType::Aifc : AudioFileType::Aiff;

        const auto fileSize = source.size();
        bool hasCommon = false;
        bool hasSound = false;
        std::uint64_t soundBytes = 0;
        std::uint64_t pos = 12;

        while (pos + 8 <= fileSize)
        {
            std::uint8_t chunk[8] {};

            if (! source.read (pos, chunk, sizeof (chunk)))
                break;

            const std::uint64_t size = readBe (chunk + 4, 4);

            if (size > fileSize - pos - 8)
            {
                if (hasCommon && hasSound && ! isTag (chunk, "SSND"))
                    break; // octets en trop après des chunks complets

                fail (info, "truncated or corrupt AIFF file");
                return info;
            }

            if (isTag (chunk, "COMM"))
            {
                std::uint8_t body[22] {};
                const auto toRead = size < sizeof (body) ? static_cast<std::size_t> (size) : sizeof (body);

                if (! source.read (pos + 8, body, toRead) || ! parseCommonChunk (body, size, info))
                {
                    if (info.error.empty())
                        fail (info, "chunk COMM illisible");

                    return info;
                }

                hasCommon = true;
            }
            else if (isTag (chunk, "SSND"))
            {
                std::uint8_t offsets[8] {};

                if (size < 8 || ! source.read (pos + 8, offsets, sizeof (offsets)))
                {
                    fail (info, "SSND chunk too short");
                    return info;
                }

                const std::uint64_t offset = readBe (offsets, 4);

                if (offset > size - 8)
                {
                    fail (info, "chunk SSND corrompu");
                    return info;
                }

                info.dataOffset = pos + 16 + offset;
                soundBytes = size - 8 - offset;
                hasSound = true;
            }

            pos += 8 + size + (size & 1);
        }

        if (! hasCommon)
        {
            fail (info, "chunk COMM absent");
            return info;
        }

        // Un AIFF sans trame peut omettre SSND ; sinon les trames annoncées doivent être présentes.
        if (info.numFrames > 0 && (! hasSound || soundBytes / static_cast<std::uint64_t> (info.bytesPerFrame)
                                                     < static_cast<std::uint64_t> (info.numFrames)))
        {
            fail (info, "truncated AIFF data");
            return info;
        }

        info.error.clear();
        info.valid = true;
        return info;
    }
}
