#include "AudioFileBuilder.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <fstream>
#include <random>

namespace decatrack::test
{
    namespace
    {
        struct ByteWriter
        {
            std::vector<std::uint8_t> bytes;

            void tag (const char* t) { bytes.insert (bytes.end(), t, t + 4); }

            void le (std::uint64_t value, int numBytes)
            {
                for (int i = 0; i < numBytes; ++i)
                    bytes.push_back (static_cast<std::uint8_t> (value >> (8 * i)));
            }

            void be (std::uint64_t value, int numBytes)
            {
                for (int i = numBytes - 1; i >= 0; --i)
                    bytes.push_back (static_cast<std::uint8_t> (value >> (8 * i)));
            }

            void patchLe32 (std::size_t at, std::uint32_t v) { for (int i = 0; i < 4; ++i) bytes[at + i] = static_cast<std::uint8_t> (v >> (8 * i)); }
            void patchBe32 (std::size_t at, std::uint32_t v) { for (int i = 0; i < 4; ++i) bytes[at + i] = static_cast<std::uint8_t> (v >> (8 * (3 - i))); }
        };

        bool isAiff (Container c) { return c == Container::Aiff || c == Container::Aifc; }

        // Mot brut d'un échantillon (avant ordre des octets).
        std::uint64_t encodeSample (float x, const FileFormat& format, bool unsignedInt)
        {
            if (format.isFloat)
                return format.bitsPerSample == 32 ? std::bit_cast<std::uint32_t> (x)
                                                  : std::bit_cast<std::uint64_t> (static_cast<double> (x));

            const int bits = 8 * ((format.bitsPerSample + 7) / 8);
            const double maxValue = std::ldexp (1.0, bits - 1) - 1.0;
            auto q = static_cast<std::int64_t> (std::llround (std::clamp (static_cast<double> (x), -1.0, 1.0) * maxValue));

            if (unsignedInt)
                q += std::int64_t { 1 } << (bits - 1);

            return static_cast<std::uint64_t> (q) & ((bits == 64 ? ~0ull : (1ull << bits) - 1));
        }
    }

    void writeExtended80 (double value, std::uint8_t* out)
    {
        std::fill (out, out + 10, std::uint8_t { 0 });

        if (value <= 0.0)
            return;

        int exponent = 0;
        const double mantissa = std::frexp (value, &exponent); // value = mantissa * 2^exponent, mantissa in [0.5, 1)
        const auto biased = static_cast<std::uint16_t> (16383 + exponent - 1);
        const auto bits = static_cast<std::uint64_t> (std::ldexp (mantissa, 64));

        out[0] = static_cast<std::uint8_t> (biased >> 8);
        out[1] = static_cast<std::uint8_t> (biased);

        for (int i = 0; i < 8; ++i)
            out[2 + i] = static_cast<std::uint8_t> (bits >> (8 * (7 - i)));
    }

    std::vector<std::uint8_t> buildAudioFile (const render::MultiChannelBuffer& audio, const FileFormat& format)
    {
        const int numChannels = audio.numChannels();
        const auto numFrames = audio.numFrames();
        const int bytesPerSample = (format.bitsPerSample + 7) / 8;
        const bool aiff = isAiff (format.container);
        const bool littleData = ! aiff || format.compression == "sowt";
        const bool unsignedInt = ! format.isFloat && ! aiff && bytesPerSample == 1;

        ByteWriter data;

        for (std::int64_t f = 0; f < numFrames; ++f)
            for (int c = 0; c < numChannels; ++c)
            {
                const auto word = encodeSample (audio.sample (c, f), format, unsignedInt);
                littleData ? data.le (word, bytesPerSample) : data.be (word, bytesPerSample);
            }

        ByteWriter w;
        const auto dataSize = static_cast<std::uint32_t> (data.bytes.size());

        if (! aiff)
        {
            const bool extensible = format.container == Container::WavExtensible;
            const std::uint16_t type = format.isFloat ? 3 : 1;
            w.tag ("RIFF"); w.le (0, 4); w.tag ("WAVE");
            w.tag ("LIST"); w.le (4, 4); w.tag ("INFO");          // chunk ignoré par le décodeur
            w.tag ("fmt "); w.le (extensible ? 40 : 16, 4);
            w.le (extensible ? 0xFFFE : type, 2);
            w.le (static_cast<std::uint64_t> (numChannels), 2);
            w.le (static_cast<std::uint64_t> (format.sampleRate), 4);
            w.le (static_cast<std::uint64_t> (format.sampleRate) * static_cast<std::uint64_t> (numChannels * bytesPerSample), 4);
            w.le (static_cast<std::uint64_t> (numChannels * bytesPerSample), 2);
            w.le (static_cast<std::uint64_t> (format.bitsPerSample), 2);

            if (extensible)
            {
                w.le (22, 2); w.le (static_cast<std::uint64_t> (format.bitsPerSample), 2); w.le (0, 4);
                w.le (type, 2);
                const std::uint8_t guidTail[14] = { 0x00, 0x00, 0x00, 0x00, 0x10, 0x00, 0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71 };
                w.bytes.insert (w.bytes.end(), guidTail, guidTail + 14);
            }

            w.tag ("data"); w.le (dataSize, 4);
            w.bytes.insert (w.bytes.end(), data.bytes.begin(), data.bytes.end());

            if (dataSize & 1)
                w.bytes.push_back (0);

            w.patchLe32 (4, static_cast<std::uint32_t> (w.bytes.size() - 8));
            return w.bytes;
        }

        const bool aifc = format.container == Container::Aifc;
        w.tag ("FORM"); w.be (0, 4); w.tag (aifc ? "AIFC" : "AIFF");

        if (aifc)
        {
            w.tag ("FVER"); w.be (4, 4); w.be (0xA2805140, 4);
        }

        w.tag ("COMM"); w.be (aifc ? 24 : 18, 4);
        w.be (static_cast<std::uint64_t> (numChannels), 2);
        w.be (static_cast<std::uint64_t> (numFrames), 4);
        w.be (static_cast<std::uint64_t> (format.bitsPerSample), 2);
        std::uint8_t rate[10] {};
        writeExtended80 (format.sampleRate, rate);
        w.bytes.insert (w.bytes.end(), rate, rate + 10);

        if (aifc)
        {
            w.tag (format.compression.c_str());
            w.be (0, 1); w.be (0, 1); // nom vide (chaîne Pascal) + octet de remplissage
        }

        w.tag ("SSND"); w.be (dataSize + 8, 4); w.be (0, 4); w.be (0, 4);
        w.bytes.insert (w.bytes.end(), data.bytes.begin(), data.bytes.end());

        if (dataSize & 1)
            w.bytes.push_back (0);

        w.patchBe32 (4, static_cast<std::uint32_t> (w.bytes.size() - 8));
        return w.bytes;
    }

    double quantisationTolerance (const FileFormat& format)
    {
        if (format.isFloat)
            return format.bitsPerSample == 32 ? 0.0 : 1e-7;

        const int bits = 8 * ((format.bitsPerSample + 7) / 8);
        return 0.5 / (std::ldexp (1.0, bits - 1) - 1.0) + 1e-7;
    }

    render::MultiChannelBuffer makeTestSignal (int numChannels, std::int64_t numFrames)
    {
        render::MultiChannelBuffer buffer (numChannels, numFrames);

        for (int c = 0; c < numChannels; ++c)
            for (std::int64_t i = 0; i < numFrames; ++i)
                buffer.channel (c)[i] = static_cast<float> (0.9 * std::sin (0.013 * static_cast<double> (i) * (c + 1) + c)
                                                            + 0.05 * std::cos (0.37 * static_cast<double> (i)));

        return buffer;
    }

    TempDir::TempDir (const std::string& name)
    {
        // Suffixe au hasard : sous ctest -j, chaque test tourne dans son processus, et deux tests (ou deux
        // copies du dépôt) ne doivent jamais partager un dossier. create_directory échoue si le nom est pris.
        std::random_device random;
        const auto parent = std::filesystem::temp_directory_path();

        do
            directory = parent / ("decatrack_" + name + "_" + std::to_string (random()));
        while (! std::filesystem::create_directory (directory));
    }

    TempDir::~TempDir()
    {
        std::error_code error;
        std::filesystem::remove_all (directory, error);
    }

    std::filesystem::path TempDir::write (const std::string& fileName, const std::vector<std::uint8_t>& bytes) const
    {
        const auto file = directory / fileName;
        std::ofstream stream (file, std::ios::binary | std::ios::trunc);
        stream.write (reinterpret_cast<const char*> (bytes.data()), static_cast<std::streamsize> (bytes.size()));
        return file;
    }
}
