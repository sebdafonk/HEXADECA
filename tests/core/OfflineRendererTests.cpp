#include <catch2/catch_test_macros.hpp>

#include <AllocationTracker.h>
#include <AudioFileBuilder.h>
#include <decatrack/core/Constants.h>
#include <decatrack/core/render/DemoProject.h>
#include <decatrack/core/render/OfflineRenderer.h>
#include <decatrack/core/render/RenderCompare.h>
#include <decatrack/core/render/RenderFiles.h>
#include <decatrack/core/render/TestToneGenerator.h>

#include <filesystem>
#include <vector>

using namespace decatrack;
using namespace decatrack::render;
using decatrack::test::ScopedAllocationCounter;

namespace
{
    MultiChannelBuffer renderDemo (RenderSettings settings)
    {
        const auto project = makeDemoProject();
        TestToneGenerator generator (project);
        OfflineRenderer renderer;
        REQUIRE (renderer.render (settings, generator));
        return renderer.output();
    }

    RenderSettings demoSettings (double seconds, int blockSize)
    {
        RenderSettings settings;
        settings.sampleRate = 48000.0;
        settings.seconds = seconds;
        settings.blockSize = blockSize;
        settings.bpm = 120.0;
        return settings;
    }
}

TEST_CASE ("Offline render has the exact requested length", "[core][render]")
{
    const auto project = makeDemoProject();
    TestToneGenerator generator (project);
    OfflineRenderer renderer;

    RenderSettings settings;
    settings.sampleRate = 44100.0;
    settings.seconds = 1.5;
    settings.blockSize = 512;

    REQUIRE (renderer.render (settings, generator));
    CHECK (renderer.output().numChannels() == kNumTrackBusChannels);
    CHECK (renderer.output().numFrames() == 66150);
    CHECK (renderer.samplesRendered() == 66150);
    CHECK (renderer.blocksProcessed() == (66150 + 511) / 512);

    // Durée qui ne tombe pas sur un échantillon entier : arrondi au plus proche.
    settings.seconds = 0.1234567;
    REQUIRE (renderer.render (settings, generator));
    CHECK (renderer.output().numFrames() == samplesForDuration (0.1234567, 44100.0));
    CHECK (renderer.output().numFrames() == 5444);

    // Le WAV annonce exactement le même nombre d'échantillons.
    const auto info = parseWav (encodeWav (renderer.output(), 0, kChannelsPerBus, 44100, WavSampleFormat::Pcm24));
    REQUIRE (info.valid);
    CHECK (info.numFrames == 5444);
}

TEST_CASE ("Offline render is deterministic byte for byte", "[core][render]")
{
    const auto first = renderDemo (demoSettings (3.0, 512));
    const auto second = renderDemo (demoSettings (3.0, 512));

    CHECK (compareRenders (first, second).identical);
    CHECK (fingerprint (first) == fingerprint (second));

    for (const auto format : { WavSampleFormat::Pcm16, WavSampleFormat::Pcm24, WavSampleFormat::Float32 })
    {
        const auto a = encodeWav (first, 0, first.numChannels(), 48000, format);
        const auto b = encodeWav (second, 0, second.numChannels(), 48000, format);
        REQUIRE_FALSE (a.empty());
        CHECK (a == b);
    }

    // Le rendu n'est pas muet : sinon le test ne prouverait rien.
    CHECK (channelStats (first, 0).peak > 0.1f);
}

TEST_CASE ("Offline render does not depend on block size", "[core][render]")
{
    const auto reference = renderDemo (demoSettings (2.5, 512));

    for (const int blockSize : { 1, 7, 64, 480, 4096, 200000 })
    {
        const auto other = renderDemo (demoSettings (2.5, blockSize));
        const auto diff = compareRenders (reference, other);

        INFO ("taille de bloc " << blockSize << ", ecart max " << diff.maxAbsDifference
              << " canal " << diff.channel << " echantillon " << diff.frame);
        CHECK (diff.identical);
    }

    // Tailles irrégulières, comme un hôte qui varie d'un bloc à l'autre.
    auto settings = demoSettings (2.5, 512);
    settings.blockSizes = { 1, 333, 17, 1024, 5, 6000, 2 };
    CHECK (compareRenders (reference, renderDemo (settings)).identical);
}

TEST_CASE ("Offline renderer processes blocks without allocating", "[core][render][realtime]")
{
    const auto project = makeDemoProject();
    TestToneGenerator generator (project);
    OfflineRenderer renderer;

    auto settings = demoSettings (2.0, 256);
    settings.blockSizes = { 256, 13, 1000 };
    REQUIRE (renderer.prepare (settings, generator));

    std::size_t allocations = 0;
    int blocks = 0;

    {
        ScopedAllocationCounter counter;

        while (renderer.processNextBlock())
            ++blocks;

        allocations = counter.allocations();
    }

    CHECK (allocations == 0);
    CHECK (blocks > 100);
    CHECK (renderer.samplesRendered() == renderer.totalSamples());
    CHECK (generator.notesStarted() > 0);
}

TEST_CASE ("Offline renderer rejects invalid settings", "[core][render]")
{
    const auto project = makeDemoProject();
    TestToneGenerator generator (project);
    OfflineRenderer renderer;

    auto settings = demoSettings (1.0, 0);
    CHECK_FALSE (renderer.render (settings, generator));
    CHECK_FALSE (renderer.processNextBlock());

    settings = demoSettings (1.0, 512);
    settings.sampleRate = 0.0;
    CHECK_FALSE (renderer.render (settings, generator));

    settings = demoSettings (1.0, 512);
    settings.blockSizes = { 64, -1 };
    CHECK_FALSE (renderer.render (settings, generator));

    // Durée nulle : valide, mais rien à rendre.
    settings = demoSettings (0.0, 512);
    CHECK (renderer.render (settings, generator));
    CHECK (renderer.output().numFrames() == 0);
    CHECK (renderer.blocksProcessed() == 0);
}

TEST_CASE ("Offline render writes one wav per bus and a multichannel wav", "[core][render][wav]")
{
    const auto output = renderDemo (demoSettings (0.5, 512));
    const decatrack::test::TempDir dir ("render_test");
    const auto& directory = dir.path();

    const auto files = writeBusWavs (output, directory, "demo_", 48000, WavSampleFormat::Pcm16);
    REQUIRE (files.size() == static_cast<std::size_t> (kCueOutputBus));
    CHECK (files.front().filename() == "demo_Main.wav");
    CHECK (files.back().filename() == "demo_T" + std::to_string (kNumTracks) + ".wav");

    for (const auto& file : files)
    {
        const auto info = parseWav (readBinaryFile (file));
        REQUIRE (info.valid);
        CHECK (info.numChannels == kChannelsPerBus);
        CHECK (info.numFrames == 24000);
    }

    const auto multi = directory / "all.wav";
    REQUIRE (writeMultichannelWav (output, multi, 48000, WavSampleFormat::Float32));

    MultiChannelBuffer reread;
    REQUIRE (decodeWav (readBinaryFile (multi), reread));
    CHECK (compareRenders (output, reread).identical); // float 32 : relu bit à bit
}
