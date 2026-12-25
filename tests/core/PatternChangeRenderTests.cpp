#include <catch2/catch_test_macros.hpp>

#include "AllocationTracker.h"
#include "SamplerTestSupport.h"
#include "ReferenceFingerprint.h"

#include <decatrack/core/render/RenderCompare.h>

#include <memory>

// Chaînes et changement de pattern dans le moteur complet (module 2.8).
using namespace decatrack;

namespace
{
    // A01 : T1 sur la part 1 ; A02 : T1 et T2 sur la part 2 (autre réglage de T1).
    model::Project makeChainProject()
    {
        model::Project project;

        for (int part = 0; part < 2; ++part)
            for (int t = 0; t < 2; ++t)
            {
                auto& sound = project.editPart (0, part).track (t);
                sound.machine = model::MachineType::Flex;
                sound.sampleSlot = 0;
            }

        project.editPart (0, 1).track (0).setParam (model::ParamId::Pitch, 7.0f);
        project.editPart (0, 1).track (0).setParam (model::ParamId::Pan, -0.5f);

        auto& first = project.editPattern (0, 0);
        first.setLength (8);
        first.step (0, 0).trig = model::TrigType::Sample;
        first.step (0, 4).trig = model::TrigType::Sample;

        auto& second = project.editPattern (0, 1);
        second.setLength (6);
        second.setPartIndex (1);
        second.setScale (model::PatternScale::Two);
        second.step (0, 0).trig = model::TrigType::Sample;
        second.step (1, 3).trig = model::TrigType::Sample;
        second.step (1, 3).setMicroTiming (-5);

        project.setSelection ({ 0, { 0, 1 } });
        return project;
    }

    test::VoiceSampleFixture makeFixture (const std::string& name)
    {
        return { name, test::makeRamp (1, 24000), 48000 };
    }
}

TEST_CASE ("A chain render does not depend on block size and does not allocate", "[core][banks][render][realtime]")
{
    auto fixture = makeFixture ("banks_blocks");
    const auto project = makeChainProject();

    const auto regular = test::renderSamplerProject (project, fixture, { 512 }, 2.0);
    const auto irregular = test::renderSamplerProject (project, fixture, { 1, 37, 512, 100, 4096, 3 }, 2.0);
    CHECK (render::compareRenders (regular, irregular).identical);

    // La chaîne change bien le rendu : A01 seul sonne autrement.
    auto single = project;
    single.setSelection ({});
    CHECK_FALSE (render::compareRenders (regular, test::renderSamplerProject (single, fixture, { 512 }, 2.0)).identical);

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
    CHECK (sampler.notesStarted() >= 6); // un cycle et demi de la chaîne
}

TEST_CASE ("Chain render matches its stored fingerprint", "[core][banks][reference]")
{
    // Deux patterns à parts, longueurs et échelles différentes, en chaîne : même empreinte en
    // Debug et Release.
    auto fixture = makeFixture ("banks_reference");
    const auto out = test::renderSamplerProject (makeChainProject(), fixture, { 512 }, 2.0);

    constexpr std::uint64_t kChainFingerprint = 0xf066a9ab544d311full; // valeur fixée au module 2.8
    INFO ("empreinte 0x" << std::hex << render::fingerprint (out));
    CHECK (test::referenceFingerprint (out) == kChainFingerprint);
}
