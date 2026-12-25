#include <catch2/catch_test_macros.hpp>

#include <decatrack/core/Constants.h>
#include <decatrack/core/render/WavFile.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

using namespace decatrack;
using namespace decatrack::render;

namespace
{
    std::uint32_t readLe (const std::vector<std::uint8_t>& bytes, std::size_t offset, int numBytes)
    {
        std::uint32_t value = 0;

        for (int i = 0; i < numBytes; ++i)
            value |= static_cast<std::uint32_t> (bytes[offset + static_cast<std::size_t> (i)]) << (8 * i);

        return value;
    }

    bool hasTag (const std::vector<std::uint8_t>& bytes, std::size_t offset, const char* tag)
    {
        for (std::size_t i = 0; i < 4; ++i)
            if (bytes[offset + i] != static_cast<std::uint8_t> (tag[i]))
                return false;

        return true;
    }

    MultiChannelBuffer makeRamp (int numChannels, std::int64_t numFrames)
    {
        MultiChannelBuffer buffer (numChannels, numFrames);

        for (int c = 0; c < numChannels; ++c)
            for (std::int64_t i = 0; i < numFrames; ++i)
                buffer.channel (c)[i] = static_cast<float> ((i % 200) - 100) / 100.0f * (c % 2 == 0 ? 1.0f : -0.5f);

        return buffer;
    }
}

TEST_CASE ("Wav writer produces a valid 16 bit stereo header", "[core][wav]")
{
    const auto buffer = makeRamp (2, 100);
    const auto bytes = encodeWav (buffer, 0, 2, 48000, WavSampleFormat::Pcm16);

    REQUIRE (bytes.size() == 44 + 100 * 4);

    // Octets bruts : en-tête canonique de 44 octets, little-endian.
    CHECK (hasTag (bytes, 0, "RIFF"));
    CHECK (readLe (bytes, 4, 4) == bytes.size() - 8);
    CHECK (hasTag (bytes, 8, "WAVE"));
    CHECK (hasTag (bytes, 12, "fmt "));
    CHECK (readLe (bytes, 16, 4) == 16);
    CHECK (readLe (bytes, 20, 2) == kWavFormatPcm);
    CHECK (readLe (bytes, 22, 2) == 2);
    CHECK (readLe (bytes, 24, 4) == 48000);
    CHECK (readLe (bytes, 28, 4) == 48000 * 4);
    CHECK (readLe (bytes, 32, 2) == 4);
    CHECK (readLe (bytes, 34, 2) == 16);
    CHECK (hasTag (bytes, 36, "data"));
    CHECK (readLe (bytes, 40, 4) == 400);

    const auto info = parseWav (bytes);
    REQUIRE (info.valid);
    CHECK (info.numFrames == 100);
    CHECK (info.dataOffset == 44);
    CHECK (info.factFrames == -1);
}

TEST_CASE ("Wav writer uses extensible format for multichannel float", "[core][wav]")
{
    const auto buffer = makeRamp (kNumOutputChannels, 257);
    const auto bytes = encodeWav (buffer, 0, kNumOutputChannels, 44100, WavSampleFormat::Float32);
    const auto info = parseWav (bytes);

    REQUIRE (info.valid);
    CHECK (info.formatTag == kWavFormatExtensible);
    CHECK (info.sampleType == kWavFormatFloat);
    CHECK (info.numChannels == kNumOutputChannels);
    CHECK (info.bitsPerSample == 32);
    CHECK (info.blockAlign == kNumOutputChannels * 4);
    CHECK (info.byteRate == static_cast<std::uint32_t> (44100 * kNumOutputChannels * 4));
    CHECK (info.channelMask == 0);
    CHECK (info.factFrames == 257);
    CHECK (info.numFrames == 257);
    CHECK (info.riffSize == bytes.size() - 8);
    CHECK (readLe (bytes, 16, 4) == 40);
}

TEST_CASE ("Wav 24 bit stereo is extensible and odd mono data is padded", "[core][wav]")
{
    const auto stereo = makeRamp (2, 10);
    const auto stereoInfo = parseWav (encodeWav (stereo, 0, 2, 96000, WavSampleFormat::Pcm24));

    REQUIRE (stereoInfo.valid);
    CHECK (stereoInfo.formatTag == kWavFormatExtensible);
    CHECK (stereoInfo.sampleType == kWavFormatPcm);
    CHECK (stereoInfo.channelMask == 0x3);
    CHECK (stereoInfo.blockAlign == 6);

    const auto mono = makeRamp (1, 3);
    const auto bytes = encodeWav (mono, 0, 1, 48000, WavSampleFormat::Pcm24);
    const auto info = parseWav (bytes);

    REQUIRE (info.valid);
    CHECK (info.dataSize == 9);
    CHECK (bytes.size() % 2 == 0);          // octet de remplissage après les données
    CHECK (info.riffSize == bytes.size() - 8);
    CHECK (info.numFrames == 3);
}

TEST_CASE ("Wav samples are little endian, rounded and clipped", "[core][wav]")
{
    MultiChannelBuffer buffer (1, 4);
    buffer.channel (0)[0] = 0.5f;
    buffer.channel (0)[1] = -1.0f;
    buffer.channel (0)[2] = 2.0f;                                     // écrêté à 1
    buffer.channel (0)[3] = std::numeric_limits<float>::quiet_NaN();  // -> 0

    const auto bytes = encodeWav (buffer, 0, 1, 48000, WavSampleFormat::Pcm16);
    REQUIRE (bytes.size() == 44 + 8);

    CHECK (readLe (bytes, 44, 2) == 0x4000);                           // 0.5 * 32767 arrondi = 16384
    CHECK (readLe (bytes, 46, 2) == static_cast<std::uint16_t> (-32767));
    CHECK (readLe (bytes, 48, 2) == 32767);
    CHECK (readLe (bytes, 50, 2) == 0);

    const auto bytes24 = encodeWav (buffer, 0, 1, 48000, WavSampleFormat::Pcm24);
    const auto info = parseWav (bytes24);
    REQUIRE (info.valid);
    CHECK (readLe (bytes24, info.dataOffset, 3) == 0x400000);         // 0.5 * 8388607 arrondi
}

TEST_CASE ("Wav round trip keeps samples within quantisation step", "[core][wav]")
{
    const auto buffer = makeRamp (3, 500);

    struct Case { WavSampleFormat format; double tolerance; };

    for (const auto& c : { Case { WavSampleFormat::Pcm16, 0.5 / 32767.0 + 1e-7 },
                           Case { WavSampleFormat::Pcm24, 0.5 / 8388607.0 + 1e-7 },
                           Case { WavSampleFormat::Float32, 0.0 } })
    {
        MultiChannelBuffer decoded;
        REQUIRE (decodeWav (encodeWav (buffer, 0, 3, 48000, c.format), decoded));
        REQUIRE (decoded.numChannels() == 3);
        REQUIRE (decoded.numFrames() == 500);

        double maxError = 0.0;

        for (int ch = 0; ch < 3; ++ch)
            for (std::int64_t i = 0; i < 500; ++i)
                maxError = std::max (maxError, std::abs (static_cast<double> (decoded.sample (ch, i)) - buffer.sample (ch, i)));

        CHECK (maxError <= c.tolerance);
    }
}

TEST_CASE ("Wav writer rejects invalid arguments", "[core][wav]")
{
    const auto buffer = makeRamp (2, 10);

    CHECK (encodeWav (buffer, 0, 3, 48000, WavSampleFormat::Pcm16).empty());
    CHECK (encodeWav (buffer, -1, 2, 48000, WavSampleFormat::Pcm16).empty());
    CHECK (encodeWav (buffer, 0, 2, 0, WavSampleFormat::Pcm16).empty());
    CHECK_FALSE (parseWav (std::vector<std::uint8_t> (10, 0)).valid);

    auto truncated = encodeWav (buffer, 0, 2, 48000, WavSampleFormat::Pcm16);
    truncated.resize (truncated.size() - 4);
    CHECK_FALSE (parseWav (truncated).valid);
}
