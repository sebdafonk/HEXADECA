#include <catch2/catch_test_macros.hpp>

#include "AllocationTracker.h"
#include "AudioFileBuilder.h"
#include "MixerTestSupport.h"
#include "ReferenceFingerprint.h"

#include <decatrack/core/render/DemoKit.h>
#include <decatrack/core/render/DemoProject.h>
#include <decatrack/core/render/OfflineRenderer.h>
#include <decatrack/core/render/RenderCompare.h>
#include <decatrack/core/render/SamplerProcessor.h>
#include <decatrack/core/render/WavFile.h>

#include <cmath>
#include <memory>

using namespace decatrack;
using namespace decatrack::render;

namespace
{
    // Empreintes du rendu de référence du mixeur : kit de démo, projet de démo, réglages de
    // referenceMix() ; 2 s, 48 kHz, blocs de 512. À ne changer que si le mixeur, la voix, le
    // séquenceur ou le kit changent volontairement (réécouter : decatrack_render --mix-demo).
    constexpr std::uint64_t kMixerBufferFingerprint = 0xb023dddcc9fe3914ull;
    constexpr std::uint64_t kMixerMainWav16Fingerprint = 0xf4c6c6d0afc318d0ull;
    constexpr std::uint64_t kDemoKitFingerprint = 0x20a33eb9b52a1bd4ull;
    // Bus Cue (Cue, 2026-12-18) : pistes 1 et 3 envoyées au Cue après fader, à -3 dB.
    constexpr std::uint64_t kCueBusFingerprint = 0x202c76adcfe95eca;

    // Les kNumTracks sons du kit chargés dans les slots Flex 0..kNumTracks-1 (gestionnaire manuel).
    struct DemoKitFixture
    {
        DemoKitFixture() : dir ("mixer_demo_kit"), manager (config())
        {
            const auto files = writeDemoKit (dir.path());
            REQUIRE (files.size() == static_cast<std::size_t> (kNumTracks));

            for (int t = 0; t < kNumTracks; ++t)
                manager.loadFlex (t, files[static_cast<std::size_t> (t)]);

            REQUIRE (manager.waitUntilIdle());
        }

        static sample::SampleManagerConfig config()
        {
            sample::SampleManagerConfig c;
            c.cache = std::make_shared<sample::SampleCache>();
            c.startThreads = false;
            return c;
        }

        test::TempDir dir;
        sample::SampleManager manager;
    };

    model::Project demoWithKit()
    {
        auto project = makeDemoProject();
        useDemoKit (project, 0, 0);
        return project;
    }

    // Réglages de référence (applyDemoMix) : niveaux, balance, mute, routages, prise avant fader.
    model::Project referenceMix()
    {
        auto project = demoWithKit();
        applyDemoMix (project);
        return project;
    }

    struct RenderOptions
    {
        std::vector<int> blockSizes { 512 };
        std::uint32_t activeOutputs = 0;
        int numChannels = kNumTrackBusChannels;
    };

    MultiChannelBuffer renderWithMixer (const model::Project& project, DemoKitFixture& kit, RenderOptions options = {})
    {
        rt::SnapshotExchange<model::Project> projects;
        projects.publish (std::make_unique<model::Project> (project));

        SamplerProcessor sampler (projects, kit.manager);
        sampler.setActiveTrackOutputs (options.activeOutputs);
        OfflineRenderer renderer;

        RenderSettings settings;
        settings.seconds = 2.0;
        settings.blockSizes = options.blockSizes;
        settings.numChannels = options.numChannels;

        REQUIRE (renderer.render (settings, sampler));
        return renderer.output();
    }

    // Somme exacte des sorties séparées (dans l'ordre des pistes) des pistes retenues.
    template <typename Keep>
    bool mainIsSumOfSeparates (const MultiChannelBuffer& out, Keep keep)
    {
        for (std::int64_t k = 0; k < out.numFrames(); ++k)
        {
            float l = 0.0f, r = 0.0f;

            for (int t = 0; t < kNumTracks; ++t)
            {
                if (keep (t))
                {
                    l += out.sample (test::leftChannelOf (t), k);
                    r += out.sample (test::rightChannelOf (t), k);
                }
            }

            if (out.sample (0, k) != l || out.sample (1, k) != r)
                return false;
        }

        return true;
    }

    bool isSilent (const MultiChannelBuffer& out, int channel)
    {
        for (std::int64_t k = 0; k < out.numFrames(); ++k)
            if (out.sample (channel, k) != 0.0f)
                return false;

        return true;
    }
}

TEST_CASE ("Demo kit sounds are deterministic and click free", "[core][render][mix]")
{
    std::vector<std::uint8_t> all;

    for (int t = 0; t < test::kReferenceTracks; ++t) // le kit a 10 sons, repris au-delà
    {
        const auto a = makeDemoSound (t);
        const auto b = makeDemoSound (t);
        REQUIRE (a.audio == b.audio);
        REQUIRE (a.audio.numChannels() == 1);

        float peak = 0.0f;

        for (std::int64_t k = 0; k < a.audio.numFrames(); ++k)
            peak = std::max (peak, std::fabs (a.audio.sample (0, k)));

        INFO ("son " << a.name);
        CHECK (peak > 0.05f);
        CHECK (peak <= 1.0f);
        CHECK (std::fabs (a.audio.sample (0, a.audio.numFrames() - 1)) < 1e-3f);

        const auto wav = encodeWav (a.audio, 0, 1, 48000, WavSampleFormat::Float32);
        all.insert (all.end(), wav.begin(), wav.end());
    }

    INFO ("empreinte du kit : 0x" << std::hex << fingerprint (all));
    CHECK (fingerprint (all) == kDemoKitFingerprint);
}

TEST_CASE ("Sampler mixer sends each track to its separate output", "[core][mix][render]")
{
    DemoKitFixture kit;
    const auto out = renderWithMixer (demoWithKit(), kit);

    CHECK (mainIsSumOfSeparates (out, [] (int) { return true; }));
    CHECK_FALSE (isSilent (out, test::leftChannelOf (0)));
    CHECK (isSilent (out, test::leftChannelOf (7))); // T8 : aucun trig dans le pattern de démo
}

TEST_CASE ("Sampler auto routing follows host outputs", "[core][mix][render]")
{
    DemoKitFixture kit;
    const auto active = mix::trackOutputBit (0) | mix::trackOutputBit (3);
    const auto out = renderWithMixer (demoWithKit(), kit, { .activeOutputs = active });

    CHECK (mainIsSumOfSeparates (out, [] (int t) { return t != 0 && t != 3; }));
    CHECK_FALSE (isSilent (out, test::leftChannelOf (0)));
    CHECK_FALSE (isSilent (out, test::leftChannelOf (3)));

    // Sans sorties séparées (bus inactifs, absents de la vue) : le mix n'en dépend pas.
    const auto full = renderWithMixer (demoWithKit(), kit);
    const auto narrow = renderWithMixer (demoWithKit(), kit, { .numChannels = kChannelsPerBus });

    for (std::int64_t k = 0; k < full.numFrames(); ++k)
        REQUIRE (narrow.sample (0, k) == full.sample (0, k));
}

TEST_CASE ("Sampler mixer render does not depend on block size", "[core][mix][render]")
{
    DemoKitFixture kit;
    const auto regular = renderWithMixer (referenceMix(), kit);
    const auto irregular = renderWithMixer (referenceMix(), kit, { .blockSizes = { 1, 37, 512, 100, 4096, 3 } });
    const auto diff = compareRenders (regular, irregular);

    INFO ("ecart max " << diff.maxAbsDifference << " canal " << diff.channel << " trame " << diff.frame);
    CHECK (diff.identical);
}

TEST_CASE ("Sampler mixer processes blocks without allocating", "[core][mix][render][realtime]")
{
    DemoKitFixture kit;
    rt::SnapshotExchange<model::Project> projects;
    projects.publish (std::make_unique<model::Project> (demoWithKit()));

    SamplerProcessor sampler (projects, kit.manager);
    OfflineRenderer renderer;
    RenderSettings settings;
    settings.seconds = 2.0;
    REQUIRE (renderer.prepare (settings, sampler));

    std::size_t allocations = 0;
    int block = 0;
    bool more = true;

    while (more)
    {
        // Réglages changés en cours de route (hors compteur : publier alloue, côté message).
        if (++block % 10 == 0)
            projects.publish (std::make_unique<model::Project> (block % 20 == 0 ? demoWithKit() : referenceMix()));

        sampler.setActiveTrackOutputs (block % 30 < 15 ? 0u : 0x9u);
        test::ScopedAllocationCounter counter;
        more = renderer.processNextBlock();
        allocations += counter.allocations();
    }

    CHECK (allocations == 0);
    CHECK (sampler.notesStarted() > 0);
}

TEST_CASE ("Mixer reference render matches stored fingerprints", "[core][mix][render][reference]")
{
    DemoKitFixture kit;
    const auto out = renderWithMixer (referenceMix(), kit);
    const auto mainWav = encodeWav (out, 0, kChannelsPerBus, 48000, WavSampleFormat::Pcm16);

    CHECK (isSilent (out, test::leftChannelOf (6)));  // mute
    CHECK_FALSE (isSilent (out, test::leftChannelOf (2)));

    const auto bufferPrint = test::referenceFingerprint (out);
    const auto wavPrint = fingerprint (mainWav);

    INFO ("empreinte du tampon : 0x" << std::hex << bufferPrint);
    INFO ("empreinte du WAV 16 bits du mix : 0x" << std::hex << wavPrint);
    CHECK (bufferPrint == kMixerBufferFingerprint);
    CHECK (wavPrint == kMixerMainWav16Fingerprint);
}

TEST_CASE ("Sampler cue bus carries the cued tracks", "[core][mix][render][cue][reference]")
{
    DemoKitFixture kit;
    auto project = demoWithKit();
    project.setTrackMix (0, { .cue = true });
    project.setTrackMix (2, { .cue = true });
    project.cuePostFader = true;
    project.setCueLevel (-3.0f);

    const auto out = renderWithMixer (project, kit, { .numChannels = kNumOutputChannels });
    const float gain = mix::decibelsToGain (-3.0f);
    constexpr int cueLeft = kCueOutputBus * kChannelsPerBus;

    REQUIRE_FALSE (isSilent (out, cueLeft));

    // Les mêmes sorties séparées qu'ailleurs : la Cue est leur somme au gain du bus, dans l'ordre des pistes.
    for (std::int64_t k = 0; k < out.numFrames(); ++k)
        for (int side = 0; side < kChannelsPerBus; ++side)
        {
            const float expected = out.sample (test::leftChannelOf (0) + side, k) * gain
                                   + out.sample (test::leftChannelOf (2) + side, k) * gain;
            REQUIRE (out.sample (cueLeft + side, k) == expected);
        }

    // Rien d'autre ne change : le mix principal reste la somme des sorties séparées.
    CHECK (mainIsSumOfSeparates (out, [] (int) { return true; }));

    const auto wav = encodeWav (out, cueLeft, kChannelsPerBus, 48000, WavSampleFormat::Pcm16);
    INFO ("empreinte du WAV 16 bits du bus Cue : 0x" << std::hex << fingerprint (wav));
    CHECK (fingerprint (wav) == kCueBusFingerprint);
}
