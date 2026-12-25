#include "../support/ReferenceFingerprint.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <decatrack/core/Constants.h>
#include <decatrack/core/render/DemoProject.h>
#include <decatrack/core/render/OfflineRenderer.h>
#include <decatrack/core/render/RenderCompare.h>
#include <decatrack/core/render/TestToneGenerator.h>
#include <decatrack/core/render/WavFile.h>

#include <cmath>

using namespace decatrack;
using namespace decatrack::render;
using Catch::Matchers::WithinRel;

namespace
{
    // 48 kHz, 120 BPM : une double-croche = 6000 échantillons, le pattern de 16 pas = 2 s.
    constexpr int kStep = 6000;
    constexpr float kAmplitude = TestToneSettings {}.amplitude;

    // Empreintes du rendu de référence (projet de démo, 2 s, 48 kHz, blocs de 512).
    // Elles ne doivent changer que si le générateur de test change volontairement : dans ce cas,
    // réécouter le rendu (decatrack_render) puis mettre à jour ces valeurs.
    constexpr std::uint64_t kReferenceBufferFingerprint = 0xd11b213341561b0full;
    constexpr std::uint64_t kReferenceMainWav16Fingerprint = 0xea4e2be5f3167cb9ull;

    MultiChannelBuffer renderReference()
    {
        static const auto project = makeDemoProject();
        TestToneGenerator generator (project);
        OfflineRenderer renderer;

        RenderSettings settings;
        settings.sampleRate = 48000.0;
        settings.seconds = 2.0;
        settings.blockSize = 512;
        settings.bpm = 120.0;

        REQUIRE (renderer.render (settings, generator));
        return renderer.output();
    }

    int leftOf (int track) { return trackOutputBus (track) * kChannelsPerBus; }
    int rightOf (int track) { return leftOf (track) + 1; }
}

TEST_CASE ("Test tone render places notes on exact samples", "[core][render][reference]")
{
    const auto out = renderReference();
    REQUIRE (out.numFrames() == 96000);

    const float defaultVolume = model::paramInfo (model::ParamId::Volume).defaultValue;
    const float level = kAmplitude * defaultVolume;

    // T1 : pas 0, 4, 8, 12. L'échantillon du trig vaut exactement la crête de la note.
    CHECK (channelStats (out, leftOf (0)).firstNonZero == 0);
    for (const int step : { 0, 4, 8, 12 })
    {
        CHECK (out.sample (leftOf (0), step * kStep) == level);
        CHECK (out.sample (leftOf (0), step * kStep - (step > 0 ? 1 : 0)) == (step > 0 ? 0.0f : level));
    }

    // La note dure 0.08 s = 3840 échantillons, puis silence jusqu'au trig suivant.
    for (int i = 3840; i < 4 * kStep; ++i)
        REQUIRE (out.sample (leftOf (0), i) == 0.0f);

    CHECK (channelStats (out, leftOf (1)).firstNonZero == 4 * kStep);  // T2
    CHECK (channelStats (out, leftOf (2)).firstNonZero == 2 * kStep);  // T3
    CHECK (channelStats (out, leftOf (3)).firstNonZero == 3 * kStep);  // T4

    // T5 : p-lock Pan -1, tout à gauche.
    CHECK (channelStats (out, leftOf (4)).firstNonZero == 7 * kStep);
    CHECK (out.sample (leftOf (4), 7 * kStep) == level);
    CHECK (channelStats (out, rightOf (4)).peak == 0.0f);

    // T6 : trig Lock seul, aucune note.
    CHECK (channelStats (out, leftOf (5)).peak == 0.0f);

    // T7 : volume de la part à 0.5.
    CHECK (out.sample (leftOf (6), 0) == kAmplitude * 0.5f);

    // T10 : p-lock Volume 0.25 au pas 15.
    CHECK (channelStats (out, leftOf (9)).firstNonZero == 15 * kStep);
    CHECK (out.sample (leftOf (9), 15 * kStep) == kAmplitude * 0.25f);

    // Pistes sans trig : muettes.
    for (int track = 7; track < kNumTracks; ++track)
    {
        if (track == 9)
            continue;

        CHECK (channelStats (out, leftOf (track)).peak == 0.0f);
        CHECK (channelStats (out, rightOf (track)).peak == 0.0f);
    }
}

TEST_CASE ("Test tone main bus is the sum of track buses", "[core][render][reference]")
{
    const auto out = renderReference();

    for (int side = 0; side < kChannelsPerBus; ++side)
    {
        for (std::int64_t i = 0; i < out.numFrames(); ++i)
        {
            float sum = 0.0f; // même ordre d'addition que le générateur

            for (int track = 0; track < kNumTracks; ++track)
                sum += out.sample (leftOf (track) + side, i);

            REQUIRE (out.sample (side, i) == sum);
        }
    }
}

TEST_CASE ("Test tone pitch lock transposes the note", "[core][render][reference]")
{
    const auto out = renderReference();

    // T4 : base 220 Hz * 2^(6/12), p-lock +7 demi-tons. Partie de la crête (phase 0.25),
    // l'onde devient négative après un quart de période.
    const double frequency = TestToneGenerator::trackFrequency (3) * TestToneGenerator::semitoneRatio (7);
    const int onset = 3 * kStep;
    int firstNegative = -1;

    for (int i = onset; i < onset + 1000; ++i)
    {
        if (out.sample (leftOf (3), i) < 0.0f)
        {
            firstNegative = i - onset;
            break;
        }
    }

    CHECK (std::abs (firstNegative - 0.25 * 48000.0 / frequency) <= 1.0);
}

TEST_CASE ("Test tone semitone ratios are exact powers of two per octave", "[core][render]")
{
    CHECK (TestToneGenerator::semitoneRatio (0) == 1.0);
    CHECK (TestToneGenerator::semitoneRatio (12) == 2.0);
    CHECK (TestToneGenerator::semitoneRatio (-12) == 0.5);
    CHECK (TestToneGenerator::semitoneRatio (24) == 4.0);
    CHECK_THAT (TestToneGenerator::semitoneRatio (7), WithinRel (std::pow (2.0, 7.0 / 12.0), 1e-12));
    CHECK_THAT (TestToneGenerator::semitoneRatio (-1), WithinRel (std::pow (2.0, -1.0 / 12.0), 1e-12));
    CHECK_THAT (TestToneGenerator::semitoneRatio (-25), WithinRel (std::pow (2.0, -25.0 / 12.0), 1e-12));

    CHECK (TestToneGenerator::waveform (0.25) == 1.0f);
    CHECK (TestToneGenerator::waveform (0.75) == -1.0f);
    CHECK (TestToneGenerator::waveform (0.0) == 0.0f);
}

TEST_CASE ("Test tone reference render matches stored fingerprints", "[core][render][reference]")
{
    const auto out = renderReference();
    const auto mainWav = encodeWav (out, 0, kChannelsPerBus, 48000, WavSampleFormat::Pcm16);

    const auto bufferPrint = test::referenceFingerprint (out);
    const auto wavPrint = fingerprint (mainWav);

    INFO ("empreinte du tampon : 0x" << std::hex << bufferPrint);
    INFO ("empreinte du WAV 16 bits du mix : 0x" << std::hex << wavPrint);
    CHECK (bufferPrint == kReferenceBufferFingerprint);
    CHECK (wavPrint == kReferenceMainWav16Fingerprint);
}

TEST_CASE ("Render comparison reports the largest difference", "[core][render]")
{
    const auto a = renderReference();
    auto b = a;

    CHECK (compareRenders (a, b).identical);

    b.channel (3)[1234] += 0.125f;
    b.channel (5)[42] += 0.01f;

    const auto diff = compareRenders (a, b);
    CHECK_FALSE (diff.identical);
    CHECK (diff.sameShape);
    CHECK (diff.differingSamples == 2);
    CHECK (diff.channel == 3);
    CHECK (diff.frame == 1234);
    CHECK_THAT (diff.maxAbsDifference, WithinRel (0.125, 1e-6));
    CHECK (diff.within (0.2));
    CHECK_FALSE (diff.within (0.1));
    CHECK (fingerprint (a) != fingerprint (b));

    MultiChannelBuffer shorter (a.numChannels(), a.numFrames() - 1);
    CHECK_FALSE (compareRenders (a, shorter).sameShape);
}
