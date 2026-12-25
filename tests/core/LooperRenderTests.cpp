#include <catch2/catch_test_macros.hpp>

#include "AllocationTracker.h"
#include "LiveTestSupport.h"
#include "ReferenceFingerprint.h"

#include <decatrack/core/render/RenderCompare.h>
#include <decatrack/core/session/SceneEditing.h>

// Pickup dans le moteur, et les trois machines ensemble (module 2.10).
using namespace decatrack;
using live::LooperCommand;
using model::MachineType;
using model::ParamId;
using test::LiveScript;
using test::renderLive;

namespace
{
    constexpr std::int64_t kBar = 96000; // 16 pas à 48 kHz, 120 BPM
    constexpr std::int64_t kSeam = 96;

    model::TrackSound& soundOf (model::Project& project, int track) { return project.editPart (0, 0).track (track); }

    model::Project makePickup (float quantize)
    {
        model::Project project;
        soundOf (project, 0).machine = MachineType::Pickup;
        soundOf (project, 0).setParam (ParamId::RecQuant, quantize);
        return project;
    }

    // Thru -> Neighbor avec delay, Pickup overdubbé, Thru à trigs avec p-locks et LFO, scènes.
    model::Project makeEverything()
    {
        auto project = makePickup (2.0f); // noire
        soundOf (project, 0).setParam (ParamId::LoopFeedback, 0.7f);

        soundOf (project, 1).machine = MachineType::Thru;
        soundOf (project, 1).setParam (ParamId::InSource, 2.0f);
        soundOf (project, 1).setParam (ParamId::Gate, 1.5f);
        soundOf (project, 1).setParam (ParamId::Attack, 5.0f);
        soundOf (project, 1).setParam (ParamId::Release, 40.0f);
        soundOf (project, 1).setParam (ParamId::Lfo1Dest, 3.0f); // Pan
        soundOf (project, 1).setParam (ParamId::Lfo1Depth, 0.8f);
        soundOf (project, 1).setParam (ParamId::FilterType, 1.0f);
        soundOf (project, 1).setParam (ParamId::FilterFreq, 3000.0f);
        soundOf (project, 1).setParam (ParamId::FilterEnvDepth, 2.0f);

        soundOf (project, 2).machine = MachineType::Neighbor;
        soundOf (project, 2).setParam (ParamId::Fx1Type, 1.0f); // delay
        soundOf (project, 2).setParam (ParamId::Volume, 0.6f);

        auto& pattern = project.editPattern (0, 0);

        for (const int step : { 0, 3, 6, 11 })
            pattern.step (1, step).trig = model::TrigType::Sample;

        pattern.step (1, 6).setLock (ParamId::FilterFreq, 700.0f);
        pattern.step (1, 9).trig = model::TrigType::Lock;
        pattern.step (1, 9).setLock (ParamId::Volume, 0.3f);
        pattern.setSwing (62);
        session::setSceneLock (project, 0, 0, session::sideScene (project, 0, 0, model::kSceneSideB), 2, ParamId::Volume, 1.0f);
        session::setSceneLock (project, 0, 0, session::sideScene (project, 0, 0, model::kSceneSideB), 0, ParamId::Pan, -0.5f);
        return project;
    }

    LiveScript everythingScript()
    {
        LiveScript script;
        script.input = test::makeInputNoise (144000);
        script.presses = { { 3000, LooperCommand::Record },
                           { 30000, LooperCommand::Stop },
                           { 60000, LooperCommand::Record },
                           { 90000, LooperCommand::Stop },
                           { 121000, LooperCommand::Stop } };
        script.fader = { { 48000, 0.7f }, { 96000, 0.2f } };
        return script;
    }
}

TEST_CASE ("A Pickup loops one pattern in sync with the transport", "[core][machines][looper]")
{
    test::VoiceSampleFixture fixture ("looper_bar", test::makeConstant (1, 1000, 0.25f), 48000);
    const auto project = makePickup (4.0f); // PTN
    LiveScript script;
    script.input = test::makeInputNoise (4 * kBar);
    script.presses = { { 24000, LooperCommand::Record }, { kBar + 4800, LooperCommand::Stop } };

    for (const auto& blocks : { std::vector<int> { 512 }, std::vector<int> { 1, 997, 64 } })
    {
        const auto out = renderLive (project, fixture, script, blocks, 8.0);

        // Vide puis enregistrement : on entend l'entrée (MON auto).
        for (std::int64_t i = 0; i < 2 * kBar; ++i)
            REQUIRE (out.channel (0)[i] == script.input.channel (0)[i]);

        // Puis la mesure enregistrée (la deuxième), en boucle, à l'échantillon près.
        for (std::int64_t k = kSeam; k < kBar; ++k)
        {
            REQUIRE (out.channel (0)[2 * kBar + k] == script.input.channel (0)[kBar + k]);
            REQUIRE (out.channel (1)[3 * kBar + k] == script.input.channel (1)[kBar + k]);
        }
    }
}

TEST_CASE ("A Pickup goes through the track filter like any machine", "[core][machines][looper]")
{
    test::VoiceSampleFixture fixture ("looper_filter", test::makeConstant (1, 1000, 0.25f), 48000);
    auto project = makePickup (2.0f);
    soundOf (project, 0).setParam (ParamId::FilterType, 1.0f);
    soundOf (project, 0).setParam (ParamId::FilterFreq, 100.0f);
    LiveScript script;
    script.input = test::makeInputNoise (96000);
    const auto filtered = renderLive (project, fixture, script, { 512 }, 0.5);
    const auto plain = renderLive (makePickup (2.0f), fixture, script, { 512 }, 0.5);
    CHECK_FALSE (render::compareRenders (plain, filtered).identical);
}

TEST_CASE ("Machines render the same whatever the block size", "[core][machines][looper]")
{
    test::VoiceSampleFixture fixture ("machine_blocks", test::makeConstant (1, 1000, 0.25f), 48000);
    const auto project = makeEverything();
    auto script = everythingScript();
    script.fader.clear(); // un mouvement est pris au début du bloc suivant : dépend des blocs

    const auto reference = renderLive (project, fixture, script, { 512 }, 3.0);

    for (const auto& blocks : { std::vector<int> { 64 }, std::vector<int> { 1, 31, 1024, 7 } })
        CHECK (render::compareRenders (reference, renderLive (project, fixture, script, blocks, 3.0)).identical);
}

TEST_CASE ("Machines process without allocating", "[core][machines][looper]")
{
    test::VoiceSampleFixture fixture ("machine_alloc", test::makeConstant (1, 1000, 0.25f), 48000);
    const auto project = makeEverything();
    const auto input = test::makeInputNoise (512);

    rt::SnapshotExchange<model::Project> projects;
    projects.publish (std::make_unique<model::Project> (project));
    render::SamplerProcessor sampler (projects, fixture.manager);
    sampler.setMaxLoopSeconds (0.5);
    sampler.reserveLoopers (project);
    sampler.prepare (48000.0, 512, kNumOutputChannels);

    Transport transport;
    transport.prepare (48000.0);
    transport.setInternalPlaying (true);

    render::MultiChannelBuffer out (kNumOutputChannels, 512), in = input;
    std::vector<float*> outputs, inputs;

    for (int c = 0; c < kNumOutputChannels; ++c)
        outputs.push_back (out.channel (c));

    for (int c = 0; c < kNumInputChannels; ++c)
        inputs.push_back (in.channel (c));

    test::ScopedAllocationCounter counter;

    for (int block = 0; block < 400; ++block)
    {
        if (block == 5 || block == 60 || block == 120 || block == 200)
            sampler.looperCommand (0, LooperCommand::Record);

        if (block == 300)
            sampler.looperCommand (0, LooperCommand::Clear);

        sampler.setCrossfader (block < 100 ? 0.0f : 0.6f);

        if (block == 350)
            transport.setInternalPlaying (false);

        const render::AudioBlockView view { outputs.data(), kNumOutputChannels, 512 };
        view.clear();
        transport.beginBlock (nullptr, 512);
        sampler.setInput ({ inputs.data(), kNumInputChannels, 512 });
        sampler.process (transport, view);
    }

    CHECK (counter.allocations() == 0);
}

TEST_CASE ("Machine render matches its stored fingerprint", "[core][machines][reference]")
{
    // Les trois machines, le looper, les scènes : même empreinte en Debug et Release.
    test::VoiceSampleFixture fixture ("machine_reference", test::makeConstant (1, 1000, 0.25f), 48000);
    const auto out = renderLive (makeEverything(), fixture, everythingScript(), { 500 }, 3.0);

    constexpr std::uint64_t kMachineFingerprint = 0xdb52f77ed11d35acull; // valeur fixée au module 2.10
    INFO ("empreinte 0x" << std::hex << render::fingerprint (out));
    CHECK (test::referenceFingerprint (out) == kMachineFingerprint);
}
