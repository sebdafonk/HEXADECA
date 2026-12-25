#include <catch2/catch_test_macros.hpp>

#include "AllocationTracker.h"
#include "LiveTestSupport.h"
#include "ReferenceFingerprint.h"

#include <decatrack/core/render/RenderCompare.h>

#include <algorithm>
#include <cmath>

// Recorders dans le moteur (module 2.9) : trigs d'enregistrement, touches REC, slots Ri.
using namespace decatrack;
using live::RecorderCommand;
using model::ParamId;
using test::LiveScript;
using test::renderLive;

namespace
{
    constexpr std::int64_t kStep = 6000, kBar = 16 * kStep; // 48 kHz, 120 BPM

    bool allZero (const float* samples, std::int64_t count)
    {
        return std::all_of (samples, samples + count, [] (float v) { return v == 0.0f; });
    }

    model::TrackSound& soundOf (model::Project& project, int track) { return project.editPart (0, 0).track (track); }

    // La piste joue le slot Ri, son jusqu'au trig suivant, volume unité (gain de pan central).
    void playsRecorder (model::Project& project, int track, int recorderTrack)
    {
        soundOf (project, track).sampleSlot = recorderSlot (recorderTrack);
        soundOf (project, track).setParam (ParamId::Gate, 64.0f);
    }

    void sampleTrig (model::Project& project, int track, int step)
    {
        project.editPattern (0, 0).step (track, step).trig = model::TrigType::Sample;
    }

    void recordTrig (model::Project& project, int track, int step)
    {
        project.editPattern (0, 0).step (track, step).record = true;
    }

    test::VoiceSampleFixture makeFixture (const char* name)
    {
        return { name, test::makeConstant (1, 1000, 0.25f), 48000 };
    }

    // Resampling en direct, sur place et à côté, avec hauteur, boucle, stretch, slice, p-locks.
    model::Project makeEverything()
    {
        model::Project project;
        playsRecorder (project, 0, 3); // lit R4, piste plus basse que celle qui enregistre
        sampleTrig (project, 0, 0);
        sampleTrig (project, 0, 5);
        soundOf (project, 0).setParam (ParamId::Loop, 1.0f);

        playsRecorder (project, 1, 3); // plus aiguë : lit devant la tête d'écriture
        soundOf (project, 1).setParam (ParamId::Pitch, 12.0f);
        sampleTrig (project, 1, 0);
        sampleTrig (project, 1, 7);

        playsRecorder (project, 2, 3);
        soundOf (project, 2).setParam (ParamId::Stretch, 1.0f);
        soundOf (project, 2).setParam (ParamId::Pitch, -5.0f);
        sampleTrig (project, 2, 2);

        recordTrig (project, 3, 0);
        recordTrig (project, 3, 8);
        project.editPattern (0, 0).step (3, 8).setLock (ParamId::RecLength, 4.0f);
        project.editPattern (0, 0).step (3, 8).setLock (ParamId::RecSource, 2.0f);
        playsRecorder (project, 3, 3);
        sampleTrig (project, 3, 4);

        playsRecorder (project, 4, 5); // slice d'un autre recorder, trig en avance
        soundOf (project, 4).setParam (ParamId::Slice, 3.0f);
        project.setSampleSetup (model::MachineType::Flex, recorderSlot (5), model::makeSampleSetup (4, 0.0f));
        sampleTrig (project, 4, 12);
        recordTrig (project, 5, 2);
        project.editPattern (0, 0).step (5, 2).setMicroTiming (-7);
        project.editPattern (0, 0).setSwing (62);
        return project;
    }
}

TEST_CASE ("A record trig records the input and the same step plays it at once", "[core][recorder]")
{
    auto fixture = makeFixture ("rec_live");
    model::Project project;
    playsRecorder (project, 0, 2); // T1 lit R3, enregistré par T3 (piste plus haute)
    sampleTrig (project, 0, 0);
    recordTrig (project, 2, 0);

    LiveScript script;
    script.input = test::makeInputNoise (kBar);
    const auto out = renderLive (project, fixture, script, { 512 }, 1.0);

    // Passé l'anti-clic du départ, la piste restitue l'entrée à un gain constant.
    const float gain = out.channel (0)[1000] / script.input.channel (0)[1000];
    CHECK (gain > 0.5f);

    for (std::int64_t k = 1000; k < kStep * 3; ++k)
        REQUIRE (std::abs (out.channel (0)[k] - script.input.channel (0)[k] * gain) < 1.0e-6f);
}

TEST_CASE ("A recording plays again once finished", "[core][recorder]")
{
    auto fixture = makeFixture ("rec_replay");
    model::Project project;
    playsRecorder (project, 0, 0);
    soundOf (project, 0).setParam (ParamId::Gate, 4.0f);
    soundOf (project, 0).setParam (ParamId::RecLength, 4.0f);
    recordTrig (project, 0, 0);
    project.editPattern (0, 0).step (0, 0).condition = model::makeCondition (static_cast<int> (model::ConditionType::First), 0, 0);
    sampleTrig (project, 0, 8); // le son du début de mesure, deux temps plus tard

    LiveScript script;
    script.input = test::makeInputNoise (2 * kBar);
    const auto out = renderLive (project, fixture, script, { 512 }, 4.0);
    const float gain = out.channel (0)[8 * kStep + 1000] / script.input.channel (0)[1000];

    for (std::int64_t k = 1000; k < 4 * kStep - 1000; ++k)
    {
        REQUIRE (std::abs (out.channel (0)[8 * kStep + k] - script.input.channel (0)[k] * gain) < 1.0e-6f);
        // La mesure suivante rejoue le même son : le trig 1ST n'a pas réenregistré.
        REQUIRE (out.channel (0)[kBar + 8 * kStep + k] == out.channel (0)[8 * kStep + k]);
    }
}

TEST_CASE ("REC keys record from the pattern start and clear", "[core][recorder]")
{
    auto fixture = makeFixture ("rec_keys");
    model::Project project;
    playsRecorder (project, 1, 0);
    soundOf (project, 0).setParam (ParamId::RecLength, 8.0f);
    sampleTrig (project, 1, 0);

    LiveScript script;
    script.input = test::makeInputNoise (4 * kBar);
    script.records = { { 3000, RecorderCommand::Record, 0 },          // calé sur le pattern suivant
                       { 2 * kBar + 3000, RecorderCommand::Clear, 0 } };
    const auto out = renderLive (project, fixture, script, { 512 }, 8.0);

    CHECK (allZero (out.channel (0), kBar));
    const float gain = out.channel (0)[kBar + 1000] / script.input.channel (0)[kBar + 1000];
    CHECK (gain > 0.5f);

    for (std::int64_t k = 1000; k < 7 * kStep; ++k)
        REQUIRE (std::abs (out.channel (0)[kBar + k] - script.input.channel (0)[kBar + k] * gain) < 1.0e-6f);

    // La note en cours finit sur son son ; après la suppression, plus de nouvelle note.
    CHECK_FALSE (allZero (out.channel (0) + 2 * kBar + 1000, 1000));
    CHECK (allZero (out.channel (0) + 3 * kBar + 1000, kStep));
}

TEST_CASE ("Recorders render the same whatever the block size", "[core][recorder]")
{
    auto fixture = makeFixture ("rec_blocks");
    const auto project = makeEverything();
    LiveScript script;
    script.input = test::makeInputNoise (2 * kBar);

    const auto reference = renderLive (project, fixture, script, { 512 }, 4.0);
    CHECK_FALSE (allZero (reference.channel (0), 2 * kBar));

    for (const auto& blocks : { std::vector<int> { 64 }, std::vector<int> { 1, 31, 1024, 7 } })
        CHECK (render::compareRenders (reference, renderLive (project, fixture, script, blocks, 4.0)).identical);
}

TEST_CASE ("Recorders process without allocating", "[core][recorder]")
{
    auto fixture = makeFixture ("rec_alloc");
    const auto project = makeEverything();
    auto input = test::makeInputNoise (512);

    rt::SnapshotExchange<model::Project> projects;
    projects.publish (std::make_unique<model::Project> (project));
    render::SamplerProcessor sampler (projects, fixture.manager);
    sampler.setMaxLoopSeconds (3.0);
    sampler.reserveLoopers (project);
    sampler.reserveRecorders (1u << 7);
    sampler.prepare (48000.0, 512, kNumOutputChannels);

    Transport transport;
    transport.prepare (48000.0);
    transport.setInternalPlaying (true);

    render::MultiChannelBuffer out (kNumTrackBusChannels, 512);
    std::vector<float*> outputs, inputs;

    for (int c = 0; c < kNumTrackBusChannels; ++c)
        outputs.push_back (out.channel (c));

    for (int c = 0; c < kNumInputChannels; ++c)
        inputs.push_back (input.channel (c));

    test::ScopedAllocationCounter counter;

    for (int block = 0; block < 400; ++block)
    {
        if (block == 5 || block == 210) // début puis fin, calés sur le pattern
            sampler.recorderCommand (7, RecorderCommand::Record);

        if (block == 300)
            sampler.recorderCommand (7, RecorderCommand::Stop);

        if (block == 200)
            sampler.recorderCommand (3, RecorderCommand::Clear);

        if (block == 350)
            transport.setInternalPlaying (false);

        const render::AudioBlockView view { outputs.data(), kNumTrackBusChannels, 512 };
        view.clear();
        transport.beginBlock (nullptr, 512);
        sampler.setInput ({ inputs.data(), kNumInputChannels, 512 });
        sampler.process (transport, view);
    }

    CHECK (counter.allocations() == 0);
    CHECK (sampler.recorderStatus (7).filled);
}

TEST_CASE ("Recorder render matches its stored fingerprint", "[core][recorder][reference]")
{
    auto fixture = makeFixture ("rec_reference");
    LiveScript script;
    script.input = test::makeInputNoise (2 * kBar);
    script.records = { { 3000, RecorderCommand::Record, 7 } };
    const auto out = renderLive (makeEverything(), fixture, script, { 500 }, 4.0);

    constexpr std::uint64_t kRecorderFingerprint = 0x2b7be8fde16d58f2ull; // valeur fixée au module 2.9
    INFO ("empreinte 0x" << std::hex << render::fingerprint (out));
    CHECK (test::referenceFingerprint (out) == kRecorderFingerprint);
}

TEST_CASE ("A recorder can resample a track after its effects", "[core][recorder]")
{
    auto fixture = makeFixture ("rec_internal");
    model::Project project;
    soundOf (project, 0).sampleSlot = 0;
    soundOf (project, 0).setParam (ParamId::Gate, 64.0f);
    sampleTrig (project, 0, 0); // T1 joue le sample constant
    soundOf (project, 1).setParam (ParamId::RecSource, 4.0f);  // pas d'entrée
    soundOf (project, 1).setParam (ParamId::RecSource2, 2.0f); // T1
    recordTrig (project, 1, 0);
    playsRecorder (project, 2, 1);
    sampleTrig (project, 2, 8);

    LiveScript script;
    script.input = test::makeInputNoise (kBar);
    const auto whole = renderLive (project, fixture, script, { 512 }, 2.0);
    const auto pieces = renderLive (project, fixture, script, { 1, 7, 64, 300 }, 2.0);
    CHECK (render::compareRenders (whole, pieces).identical);
    CHECK (std::abs (whole.channel (0)[8 * kStep + 500]) > 0.0f);
}
