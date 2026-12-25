#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "AllocationTracker.h"
#include "SamplerTestSupport.h"
#include "VoiceTestSupport.h"
#include "ReferenceFingerprint.h"

#include <decatrack/core/render/RenderCompare.h>

// Module 2d : trigless trig et one-shot dans le moteur complet.
using namespace decatrack;
using model::ParamId;
using model::TrigType;

namespace
{
    constexpr std::int64_t kStep = 6000;           // 120 BPM, 48 kHz

    model::Step& stepOf (model::Project& project, int track, int step) { return project.editPattern (0, 0).step (track, step); }

    // Une note tenue sur T1 : filtre passe-bas a enveloppe courte et LFO sur la coupure ; au pas 9, step8.
    model::Project filterProject (TrigType step8)
    {
        model::Project project;
        auto& sound = project.editPart (0, project.pattern (0, 0).partIndex).track (0);
        sound.sampleSlot = 0;
        sound.setParam (ParamId::Gate, 16.0f);
        sound.setParam (ParamId::Sustain, 1.0f);
        sound.setParam (ParamId::FilterType, 1.0f);
        sound.setParam (ParamId::FilterFreq, 300.0f);
        sound.setParam (ParamId::FilterEnvDepth, 4.0f);
        sound.setParam (ParamId::FilterDecay, 100.0f);
        sound.setParam (ParamId::Lfo1Dest, 4.0f);  // coupure
        sound.setParam (ParamId::Lfo1Trig, 3.0f);  // ONE : un cycle apres chaque trig
        sound.setParam (ParamId::Lfo1Depth, 0.3f);
        stepOf (project, 0, 0).trig = TrigType::Sample;

        if (step8 != TrigType::None)
        {
            stepOf (project, 0, 8).trig = step8;
            stepOf (project, 0, 8).setLock (ParamId::Volume, 0.7f);
        }

        return project;
    }

    render::MultiChannelBuffer noise (std::int64_t frames)
    {
        render::MultiChannelBuffer buffer (1, frames);
        std::uint32_t state = 12345;

        for (std::int64_t k = 0; k < frames; ++k)
        {
            state = state * 1664525u + 1013904223u;
            buffer.channel (0)[k] = static_cast<float> (static_cast<int> (state >> 16) - 32768) / 65536.0f;
        }

        return buffer;
    }

    // Niveau de l'enveloppe du filtre de T1 au bloc qui contient at.
    double envelopeAt (const model::Project& project, test::VoiceSampleFixture& fixture, std::int64_t at, int* notes = nullptr)
    {
        double level = -1.0;
        test::renderSamplerProject (project, fixture, { 512 }, 1.5,
                                    [&] (const render::SamplerProcessor& s, std::int64_t start)
                                    {
                                        if (start <= at && at < start + 512)
                                            level = s.trackFx (0).getFilter().envelopeLevel();

                                        if (notes != nullptr)
                                            *notes = s.notesStarted();
                                    });
        return level;
    }
}

TEST_CASE ("Trigless trig restarts the filter envelope without playing the sample", "[core][trigless][render]")
{
    test::VoiceSampleFixture fixture ("trigless_env", noise (96000), 48000);
    const auto after = 8 * kStep + 1000;
    int notes = 0;

    CHECK (envelopeAt (filterProject (TrigType::Lock), fixture, after) == Catch::Approx (0.0));
    CHECK (envelopeAt (filterProject (TrigType::Trigless), fixture, after, &notes) > 0.3);
    CHECK (notes == 1);

    // Le LFO en mode ONE repart aussi : les deux rendus divergent au trigless trig, pas avant.
    const auto lock = test::renderSamplerProject (filterProject (TrigType::Lock), fixture, { 512 }, 1.5);
    const auto trigless = test::renderSamplerProject (filterProject (TrigType::Trigless), fixture, { 512 }, 1.5);
    bool before = true, later = true;

    for (std::int64_t k = 0; k < 8 * kStep; ++k)
        before = before && lock.sample (0, k) == trigless.sample (0, k);

    for (std::int64_t k = 8 * kStep; k < 9 * kStep; ++k)
        later = later && lock.sample (0, k) == trigless.sample (0, k);

    CHECK (before);
    CHECK_FALSE (later);
}

TEST_CASE ("Engine one-shots can be disarmed and re-armed", "[core][oneshot][render]")
{
    test::VoiceSampleFixture fixture ("oneshot_engine", noise (48000), 48000);
    auto project = filterProject (TrigType::None);
    stepOf (project, 0, 0).oneShot = true;

    rt::SnapshotExchange<model::Project> projects;
    projects.publish (std::make_unique<model::Project> (project));
    render::SamplerProcessor sampler (projects, fixture.manager);
    test::ServicedProcessor driver (sampler, fixture);
    render::OfflineRenderer renderer;
    render::RenderSettings settings;
    settings.seconds = 8.0; // quatre passages
    settings.bpm = 120.0;
    REQUIRE (renderer.prepare (settings, driver));

    sampler.disarmOneShots (1u);
    CHECK (sampler.spentOneShots() == 1u); // avant meme le bloc suivant

    std::size_t allocations = 0;
    int block = 0;
    bool more = true;

    while (more)
    {
        if (block == 1)
            CHECK (sampler.notesStarted() == 0);

        if (block == 100) // dans le premier passage : armes avant le deuxieme
            sampler.armOneShots (~0u);

        fixture.service();
        test::ScopedAllocationCounter counter;
        more = renderer.processNextBlock();
        allocations += counter.allocations();
        ++block;
    }

    CHECK (allocations == 0);
    CHECK (sampler.notesStarted() == 1);
    CHECK (sampler.spentOneShots() == 1u);
    CHECK (sampler.spentRecordOneShots() == 0u);
}

TEST_CASE ("Trigless and one-shot render does not depend on block size", "[core][trigless][render][realtime]")
{
    test::VoiceSampleFixture fixture ("trigless_blocks", noise (96000), 44100, 3000);
    auto project = filterProject (TrigType::Trigless);
    stepOf (project, 0, 12).trig = TrigType::Sample;
    stepOf (project, 0, 12).oneShot = true;
    stepOf (project, 0, 12).setLock (ParamId::Pitch, 5.0f);
    stepOf (project, 0, 4).trig = TrigType::Trigless;
    stepOf (project, 0, 4).setLock (ParamId::FilterDecay, 300.0f);
    stepOf (project, 0, 4).setLock (ParamId::Pitch, -3.0f);

    const auto regular = test::renderSamplerProject (project, fixture, { 512 }, 4.0);
    const auto irregular = test::renderSamplerProject (project, fixture, { 1, 37, 512, 100, 4096, 3, 31, 33 }, 4.0);
    CHECK (render::compareRenders (regular, irregular).identical);

    rt::SnapshotExchange<model::Project> projects;
    projects.publish (std::make_unique<model::Project> (project));
    render::SamplerProcessor sampler (projects, fixture.manager);
    render::OfflineRenderer renderer;
    render::RenderSettings settings;
    settings.seconds = 2.0;
    REQUIRE (renderer.prepare (settings, sampler));

    std::size_t allocations = 0;
    bool more = true;

    while (more)
    {
        fixture.service();
        test::ScopedAllocationCounter counter;
        more = renderer.processNextBlock();
        allocations += counter.allocations();
    }

    CHECK (allocations == 0);
}

TEST_CASE ("Trigless and one-shot render matches its stored fingerprint", "[core][trigless][reference]")
{
    test::VoiceSampleFixture fixture ("trigless_reference", noise (96000), 48000);
    auto project = filterProject (TrigType::Trigless);
    stepOf (project, 0, 12).trig = TrigType::Sample;
    stepOf (project, 0, 12).oneShot = true;

    const auto out = test::renderSamplerProject (project, fixture, { 512 }, 4.0);

    constexpr std::uint64_t kTriglessFingerprint = 0xf306e213f63317f7ull; // valeur fixee au module 2d
    INFO ("empreinte 0x" << std::hex << render::fingerprint (out));
    CHECK (test::referenceFingerprint (out) == kTriglessFingerprint);
}
