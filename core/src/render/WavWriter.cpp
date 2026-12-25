#include <decatrack/core/render/WavFile.h>

#include <bit>
#include <cmath>
#include <fstream>
#include <iterator>
#include <limits>

namespace decatrack::render
{
    namespace
    {
        // Écriture little-endian dans un tampon déjà dimensionné.
        class LittleEndianOut
        {
        public:
            explicit LittleEndianOut (std::vector<std::uint8_t>& destination) : out (destination) {}

            void bytes (const char* text, std::size_t count)
            {
                for (std::size_t i = 0; i < count; ++i)
                    out[pos++] = static_cast<std::uint8_t> (text[i]);
            }

            void tag (const char (&text)[5]) { bytes (text, 4); }

            void uint (std::uint32_t value, int numBytes)
            {
                for (int i = 0; i < numBytes; ++i)
                    out[pos++] = static_cast<std::uint8_t> (value >> (8 * i));
            }

            std::size_t position() const noexcept { return pos; }

        private:
            std::vector<std::uint8_t>& out;
            std::size_t pos = 0;
        };

        float sanitise (float x) noexcept
        {
            if (! (x == x)) // NaN
                return 0.0f;

            return x < -1.0f ? -1.0f : (x > 1.0f ? 1.0f : x);
        }

        std::uint32_t toPcm (float x, double fullScale) noexcept
        {
            const auto value = static_cast<std::int32_t> (std::floor (static_cast<double> (sanitise (x)) * fullScale + 0.5));
            return static_cast<std::uint32_t> (value);
        }

        std::uint32_t encodeSample (float x, WavSampleFormat format) noexcept
        {
            switch (format)
            {
                case WavSampleFormat::Pcm16: return toPcm (x, 32767.0);
                case WavSampleFormat::Pcm24: return toPcm (x, 8388607.0);
                case WavSampleFormat::Float32: break;
            }

            // Le float est écrit tel quel (NaN et valeurs hors [-1, 1] compris) : c'est un format d'analyse.
            return std::bit_cast<std::uint32_t> (x);
        }

        std::uint32_t defaultChannelMask (int numChannels) noexcept
        {
            if (numChannels == 1) return 0x4; // centre
            if (numChannels == 2) return 0x3; // gauche + droite
            return 0;
        }
    }

    std::vector<std::uint8_t> encodeWav (std::span<const float* const> channels, std::int64_t numFrames,
                                         int sampleRate, WavSampleFormat format)
    {
        const auto numChannels = static_cast<int> (channels.size());

        if (numChannels <= 0 || numChannels > 0xFFFF || numFrames < 0 || sampleRate <= 0)
            return {};

        const int bytesPerSample = bitsPerSample (format) / 8;
        const auto blockAlign = static_cast<std::uint64_t> (numChannels) * static_cast<std::uint64_t> (bytesPerSample);
        const auto dataSize = blockAlign * static_cast<std::uint64_t> (numFrames);
        const bool isFloat = format == WavSampleFormat::Float32;
        const bool extensible = numChannels > 2 || format != WavSampleFormat::Pcm16;
        const std::uint32_t fmtSize = extensible ? 40 : 16;
        const std::uint32_t factSize = isFloat ? 12 : 0; // « fact » + taille + nombre de frames
        const std::uint64_t pad = dataSize & 1;
        const std::uint64_t riffSize = 4 + (8 + fmtSize) + factSize + (8 + dataSize + pad);

        if (riffSize > std::numeric_limits<std::uint32_t>::max() || blockAlign > 0xFFFF
            || static_cast<std::uint64_t> (numFrames) > std::numeric_limits<std::uint32_t>::max())
            return {};

        for (const auto* channel : channels)
            if (channel == nullptr && numFrames > 0)
                return {};

        std::vector<std::uint8_t> bytes (static_cast<std::size_t> (riffSize + 8), 0);
        LittleEndianOut out (bytes);

        out.tag ("RIFF");
        out.uint (static_cast<std::uint32_t> (riffSize), 4);
        out.tag ("WAVE");

        const std::uint16_t sampleType = isFloat ? kWavFormatFloat : kWavFormatPcm;

        out.tag ("fmt ");
        out.uint (fmtSize, 4);
        out.uint (extensible ? kWavFormatExtensible : sampleType, 2);
        out.uint (static_cast<std::uint32_t> (numChannels), 2);
        out.uint (static_cast<std::uint32_t> (sampleRate), 4);
        out.uint (static_cast<std::uint32_t> (static_cast<std::uint64_t> (sampleRate) * blockAlign), 4);
        out.uint (static_cast<std::uint32_t> (blockAlign), 2);
        out.uint (static_cast<std::uint32_t> (bitsPerSample (format)), 2);

        if (extensible)
        {
            out.uint (22, 2);                                       // cbSize
            out.uint (static_cast<std::uint32_t> (bitsPerSample (format)), 2); // bits valides
            out.uint (defaultChannelMask (numChannels), 4);
            out.uint (sampleType, 4);                               // GUID du sous-format :
            out.bytes ("\x00\x00\x10\x00\x80\x00\x00\xAA\x00\x38\x9B\x71", 12); // {0000000x-0000-0010-8000-00AA00389B71}
        }

        if (isFloat)
        {
            out.tag ("fact");
            out.uint (4, 4);
            out.uint (static_cast<std::uint32_t> (numFrames), 4);
        }

        out.tag ("data");
        out.uint (static_cast<std::uint32_t> (dataSize), 4);

        auto* data = bytes.data() + out.position();

        for (std::int64_t frame = 0; frame < numFrames; ++frame)
        {
            for (const auto* channel : channels)
            {
                const auto encoded = encodeSample (channel[frame], format);

                for (int b = 0; b < bytesPerSample; ++b)
                    *data++ = static_cast<std::uint8_t> (encoded >> (8 * b));
            }
        }

        return bytes; // l'éventuel octet de remplissage est déjà à zéro
    }

    std::vector<std::uint8_t> encodeWav (const MultiChannelBuffer& buffer, int firstChannel, int numChannels,
                                         int sampleRate, WavSampleFormat format)
    {
        if (firstChannel < 0 || numChannels <= 0 || firstChannel + numChannels > buffer.numChannels())
            return {};

        std::vector<const float*> channels;

        for (int c = 0; c < numChannels; ++c)
            channels.push_back (buffer.channel (firstChannel + c));

        return encodeWav (channels, buffer.numFrames(), sampleRate, format);
    }

    bool writeBinaryFile (const std::filesystem::path& file, std::span<const std::uint8_t> bytes)
    {
        std::ofstream stream (file, std::ios::binary | std::ios::trunc);

        if (! stream)
            return false;

        stream.write (reinterpret_cast<const char*> (bytes.data()), static_cast<std::streamsize> (bytes.size()));
        return static_cast<bool> (stream);
    }

    std::vector<std::uint8_t> readBinaryFile (const std::filesystem::path& file)
    {
        std::ifstream stream (file, std::ios::binary);

        if (! stream)
            return {};

        return std::vector<std::uint8_t> (std::istreambuf_iterator<char> (stream), std::istreambuf_iterator<char>());
    }
}
