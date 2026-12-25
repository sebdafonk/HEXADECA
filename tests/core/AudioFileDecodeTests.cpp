#include <catch2/catch_test_macros.hpp>

#include "AudioFileBuilder.h"

#include <decatrack/core/Constants.h>
#include <decatrack/core/sample/AudioFileFormat.h>
#include <decatrack/core/sample/SampleData.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

using namespace decatrack;
using namespace decatrack::sample;
using decatrack::test::Container;
using decatrack::test::FileFormat;

namespace
{
    double maxError (const render::MultiChannelBuffer& decoded, const render::MultiChannelBuffer& expected, int numChannels)
    {
        double error = 0.0;

        for (int c = 0; c < numChannels; ++c)
            for (std::int64_t i = 0; i < expected.numFrames(); ++i)
                error = std::max (error, std::abs (static_cast<double> (decoded.sample (c, i)) - expected.sample (c, i)));

        return error;
    }

    AudioFileInfo decodeBytes (const std::vector<std::uint8_t>& bytes, render::MultiChannelBuffer& out)
    {
        MemoryByteSource source (bytes);
        return decodeAudioFile (source, out);
    }

    std::string describe (const FileFormat& f)
    {
        static const char* names[] = { "wav", "wav-ext", "aiff", "aifc" };
        return std::string (names[static_cast<int> (f.container)]) + " " + std::to_string (f.bitsPerSample)
             + (f.isFloat ? " float " : " int ") + f.compression;
    }
}

TEST_CASE ("Decoder reads every supported wav and aiff format", "[core][sample][decode]")
{
    const auto signal = test::makeTestSignal (2, 777); // longueur impaire : octet de remplissage

    const std::vector<FileFormat> formats {
        { Container::Wav, 8, false, "", 22050.0 },
        { Container::Wav, 16, false, "", 44100.0 },
        { Container::Wav, 24, false, "", 48000.0 },
        { Container::Wav, 32, false, "", 96000.0 },
        { Container::Wav, 32, true, "", 44100.0 },
        { Container::Wav, 64, true, "", 44100.0 },
        { Container::WavExtensible, 16, false, "", 44100.0 },
        { Container::WavExtensible, 24, false, "", 88200.0 },
        { Container::WavExtensible, 32, true, "", 192000.0 },
        { Container::Aiff, 8, false, "", 11025.0 },
        { Container::Aiff, 16, false, "", 44100.0 },
        { Container::Aiff, 24, false, "", 48000.0 },
        { Container::Aiff, 32, false, "", 44100.0 },
        { Container::Aifc, 16, false, "NONE", 32000.0 },
        { Container::Aifc, 16, false, "twos", 44100.0 },
        { Container::Aifc, 16, false, "sowt", 44100.0 },
        { Container::Aifc, 24, false, "in24", 48000.0 },
        { Container::Aifc, 32, false, "in32", 48000.0 },
        { Container::Aifc, 32, true, "fl32", 44100.0 },
        { Container::Aifc, 32, true, "FL32", 44100.0 },
        { Container::Aifc, 64, true, "fl64", 96000.0 },
    };

    for (const auto& format : formats)
    {
        INFO (describe (format));
        const auto bytes = test::buildAudioFile (signal, format);

        render::MultiChannelBuffer decoded;
        const auto info = decodeBytes (bytes, decoded);

        REQUIRE (info.valid);
        CHECK (info.error.empty());
        CHECK (info.numChannels == 2);
        CHECK (info.numFrames == 777);
        CHECK (info.sampleRate == format.sampleRate);
        REQUIRE (decoded.numChannels() == 2);
        REQUIRE (decoded.numFrames() == 777);
        CHECK (maxError (decoded, signal, 2) <= test::quantisationTolerance (format));
    }
}

TEST_CASE ("Decoder keeps two channels of a multichannel file", "[core][sample][decode]")
{
    const auto signal = test::makeTestSignal (4, 100);
    const auto bytes = test::buildAudioFile (signal, { Container::WavExtensible, 24, false, "", 48000.0 });

    render::MultiChannelBuffer decoded;
    const auto info = decodeBytes (bytes, decoded);

    REQUIRE (info.valid);
    CHECK (info.numChannels == 4);
    CHECK (info.numChannelsKept() == kMaxSampleChannels);
    REQUIRE (decoded.numChannels() == kMaxSampleChannels);
    CHECK (maxError (decoded, signal, kMaxSampleChannels) <= 1e-6);

    // Le banc de rendu (decodeWav) garde tous les canaux.
    render::MultiChannelBuffer all;
    MemoryByteSource source (bytes);
    REQUIRE (decodeAudioFile (source, all, true).valid);
    CHECK (all.numChannels() == 4);
}

TEST_CASE ("Decoder reads a frame range without loading the whole file", "[core][sample][decode]")
{
    const auto signal = test::makeTestSignal (1, 1000);
    const FileFormat format { Container::Aiff, 16, false, "", 44100.0 };
    const auto bytes = test::buildAudioFile (signal, format);

    MemoryByteSource source (bytes);
    const auto info = parseAudioFile (source);
    REQUIRE (info.valid);

    std::vector<float> part (50);
    float* dest[] = { part.data() };
    std::vector<std::uint8_t> scratch;

    REQUIRE (readFrames (source, info, 900, 50, dest, 1, scratch));

    for (int i = 0; i < 50; ++i)
        CHECK (std::abs (part[static_cast<std::size_t> (i)] - signal.sample (0, 900 + i)) <= test::quantisationTolerance (format));

    CHECK_FALSE (readFrames (source, info, 990, 50, dest, 1, scratch)); // au-delà de la fin
}

TEST_CASE ("Extended 80 bit sample rates convert exactly", "[core][sample][decode]")
{
    for (const double rate : { 8000.0, 11025.0, 22050.0, 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0, 44100.5 })
    {
        std::uint8_t bytes[10] {};
        test::writeExtended80 (rate, bytes);
        CHECK (readExtended80 (bytes) == rate);
    }

    // Valeur de référence d'un en-tête AIFF réel à 44,1 kHz.
    const std::uint8_t known[10] = { 0x40, 0x0E, 0xAC, 0x44, 0, 0, 0, 0, 0, 0 };
    CHECK (readExtended80 (known) == 44100.0);

    const std::uint8_t infinity[10] = { 0x7F, 0xFF, 0x80, 0, 0, 0, 0, 0, 0, 0 };
    CHECK (readExtended80 (infinity) == 0.0);
}

TEST_CASE ("Decoder rejects corrupted files", "[core][sample][decode]")
{
    const auto signal = test::makeTestSignal (2, 64);
    const auto wav = test::buildAudioFile (signal, { Container::Wav, 16, false, "", 44100.0 });
    const auto aiff = test::buildAudioFile (signal, { Container::Aiff, 16, false, "", 44100.0 });

    const auto rejects = [] (std::vector<std::uint8_t> bytes)
    {
        render::MultiChannelBuffer out;
        const auto info = decodeBytes (bytes, out);
        INFO (info.error);
        CHECK_FALSE (info.valid);
        CHECK_FALSE (info.error.empty());
        CHECK (out.numFrames() == 0);
    };

    rejects ({});
    rejects (std::vector<std::uint8_t> (100, 0));                    // ni RIFF ni FORM
    rejects (std::vector<std::uint8_t> (wav.begin(), wav.begin() + 11));
    rejects (std::vector<std::uint8_t> (wav.begin(), wav.end() - 10)); // données tronquées
    rejects (std::vector<std::uint8_t> (aiff.begin(), aiff.end() - 10));

    auto badFormat = wav;
    badFormat[32] = 2; // après LIST : fmt commence à 24, tag de format à 32 -> ADPCM
    rejects (badFormat);

    auto noChannels = wav;
    noChannels[34] = 0;
    noChannels[35] = 0;
    rejects (noChannels);

    auto badAlign = wav;
    badAlign[44] = 3; // blockAlign incohérent
    rejects (badAlign);

    auto zeroRate = wav;
    std::fill (zeroRate.begin() + 36, zeroRate.begin() + 40, std::uint8_t { 0 });
    rejects (zeroRate);

    auto badBits = wav;
    badBits[46] = 40; // 40 bits PCM : non géré
    rejects (badBits);

    auto noWave = wav;
    noWave[8] = 'X';
    rejects (noWave);

    // AIFF-C avec une compression inconnue (ex. IMA ADPCM).
    rejects (test::buildAudioFile (signal, { Container::Aifc, 16, false, "ima4", 44100.0 }));

    // AIFF annonçant plus de trames que le chunk SSND n'en contient.
    auto aiffTooManyFrames = aiff;
    aiffTooManyFrames[23] = 0xFF; // COMM à 12 : numSampleFrames aux octets 22..25
    rejects (aiffTooManyFrames);

    // Fréquence AIFF nulle.
    auto aiffZeroRate = aiff;
    std::fill (aiffZeroRate.begin() + 28, aiffZeroRate.begin() + 38, std::uint8_t { 0 });
    rejects (aiffZeroRate);
}

TEST_CASE ("Sample data loads from disk and reports errors", "[core][sample][decode]")
{
    const test::TempDir dir ("decode_disk");
    const auto signal = test::makeTestSignal (1, 300);
    const auto file = dir.write ("mono.aif", test::buildAudioFile (signal, { Container::Aiff, 24, false, "", 48000.0 }));

    std::string error;
    const auto data = loadSampleData (file, error);
    REQUIRE (data != nullptr);
    CHECK (error.empty());
    CHECK (data->numChannels() == 1);
    CHECK (data->numFrames() == 300);
    CHECK (data->sampleRate() == 48000.0);
    CHECK (data->memoryBytes() == 300 * sizeof (float));
    CHECK (maxError (data->audio, signal, 1) <= 1e-6);

    CHECK (loadSampleData (dir.path() / "absent.wav", error) == nullptr);
    CHECK_FALSE (error.empty());

    error.clear();
    const auto garbage = dir.write ("garbage.wav", std::vector<std::uint8_t> (64, 0x55));
    CHECK (loadSampleData (garbage, error) == nullptr);
    CHECK_FALSE (error.empty());
}
