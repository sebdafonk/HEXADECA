#include <decatrack/core/render/WavFile.h>
#include <decatrack/core/sample/AudioFileFormat.h>

#include <cstring>

namespace decatrack::render
{
    namespace
    {
        std::uint32_t readUint (const std::uint8_t* p, int numBytes) noexcept
        {
            std::uint32_t value = 0;

            for (int i = 0; i < numBytes; ++i)
                value |= static_cast<std::uint32_t> (p[i]) << (8 * i);

            return value;
        }

        bool isTag (const std::uint8_t* p, const char (&tag)[5]) noexcept
        {
            return std::memcmp (p, tag, 4) == 0;
        }

        // Interprète le chunk « fmt » ; renvoie false s'il est incohérent.
        bool parseFormat (const std::uint8_t* p, std::size_t size, WavInfo& info) noexcept
        {
            if (size < 16)
                return false;

            info.formatTag = static_cast<std::uint16_t> (readUint (p, 2));
            info.sampleType = info.formatTag;
            info.numChannels = static_cast<int> (readUint (p + 2, 2));
            info.sampleRate = static_cast<int> (readUint (p + 4, 4));
            info.byteRate = readUint (p + 8, 4);
            info.blockAlign = static_cast<int> (readUint (p + 12, 2));
            info.bitsPerSample = static_cast<int> (readUint (p + 14, 2));

            if (info.formatTag == kWavFormatExtensible)
            {
                if (size < 40)
                    return false;

                info.channelMask = readUint (p + 20, 4);
                info.sampleType = static_cast<std::uint16_t> (readUint (p + 24, 2));
            }

            return info.numChannels > 0 && info.sampleRate > 0 && info.bitsPerSample > 0
                && info.blockAlign == info.numChannels * ((info.bitsPerSample + 7) / 8);
        }
    }

    WavInfo parseWav (std::span<const std::uint8_t> bytes)
    {
        WavInfo info;

        if (bytes.size() < 12 || ! isTag (bytes.data(), "RIFF") || ! isTag (bytes.data() + 8, "WAVE"))
            return info;

        info.riffSize = readUint (bytes.data() + 4, 4);

        bool hasFormat = false;
        bool hasData = false;
        std::size_t pos = 12;

        while (pos + 8 <= bytes.size())
        {
            const auto* chunk = bytes.data() + pos;
            const std::size_t size = readUint (chunk + 4, 4);
            const auto* body = chunk + 8;

            if (size > bytes.size() - pos - 8)
                return info; // chunk tronqué

            if (isTag (chunk, "fmt "))
            {
                if (! parseFormat (body, size, info))
                    return info;

                hasFormat = true;
            }
            else if (isTag (chunk, "fact") && size >= 4)
            {
                info.factFrames = readUint (body, 4);
            }
            else if (isTag (chunk, "data"))
            {
                info.dataOffset = pos + 8;
                info.dataSize = size;
                hasData = true;
            }

            pos += 8 + size + (size & 1);
        }

        if (! hasFormat || ! hasData)
            return info;

        info.numFrames = static_cast<std::int64_t> (info.dataSize / static_cast<std::size_t> (info.blockAlign));
        info.valid = true;
        return info;
    }

    bool decodeWav (std::span<const std::uint8_t> bytes, MultiChannelBuffer& out)
    {
        // Un seul décodeur pour tout le noyau : celui du gestionnaire de samples (module 1.1).
        // Tous les canaux sont gardés : le banc relit ses rendus multicanaux.
        sample::MemoryByteSource source (bytes);
        return sample::decodeAudioFile (source, out, true).valid;
    }
}
