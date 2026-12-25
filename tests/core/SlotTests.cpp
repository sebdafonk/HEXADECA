#include <catch2/catch_test_macros.hpp>

#include "VoiceTestSupport.h"

#include <decatrack/core/model/ProjectSerializer.h>
#include <decatrack/core/render/SamplerProcessor.h>
#include <decatrack/core/seq/TrigParams.h>
#include <decatrack/core/session/ControlMapping.h>
#include <decatrack/core/session/LockEditing.h>
#include <decatrack/core/session/SlotEditing.h>

#include <cmath>
#include <memory>
#include <vector>

using namespace decatrack;
using namespace decatrack::session;
using model::ParamId;

// Slots de samples (128 Flex + 128 Static par projet) et verrou de sample d'un pas.
namespace
{
    constexpr PatternRef kRef { 0, 0 };

    // Deux samples constants : slot Flex 0 (0.25) et slot Flex 1 (-0.5).
    struct TwoSamples
    {
        explicit TwoSamples (const std::string& name) : fixture (name, test::makeConstant (2, 48000, 0.25f), 48000)
        {
            const auto bytes = render::encodeWav (test::makeConstant (2, 48000, -0.5f), 0, 2, 48000,
                                                  render::WavSampleFormat::Float32);
            fixture.manager.loadFlex (1, fixture.dir.write ("other.wav", bytes));
            fixture.manager.waitUntilIdle();
        }

        // Premier échantillon non nul après le fondu d'attaque, au pas 1.
        float firstStep (const model::Project& project, bool playing, int playedSlot = 0)
        {
            rt::SnapshotExchange<model::Project> projects;
            projects.publish (std::make_unique<model::Project> (project));
            render::SamplerProcessor sampler (projects, fixture.manager);
            Transport transport;
            transport.prepare (48000.0);
            transport.setInternalTempo (120.0);
            transport.setInternalPlaying (playing);
            sampler.prepare (48000.0, 2048, 2);

            if (playedSlot > 0)
                sampler.playNote (0, 0, 0, playedSlot);

            std::vector<float> l (2048, 0.0f), r (2048, 0.0f);
            float* channels[] = { l.data(), r.data() };
            fixture.service();
            transport.beginBlock (nullptr, 2048);
            sampler.process (transport, { channels, 2, 2048 });
            return l[1000];
        }

        test::VoiceSampleFixture fixture;
    };

    model::Project trigOnFirstStep()
    {
        model::Project project;
        setTrackSlot (project, kRef, 0, 0);
        project.editPattern (0, 0).step (0, 0).trig = model::TrigType::Sample;
        return project;
    }
}

TEST_CASE ("Sample lock plays another slot on that step", "[core][slots][render]")
{
    TwoSamples samples ("slot_lock_trig"); // un dossier par test : ils tournent en parallèle
    auto project = trigOnFirstStep();
    CHECK (samples.firstStep (project, true) > 0.05f);

    REQUIRE (setSampleLock (project, kRef, 0, 0, 1));
    CHECK (samples.firstStep (project, true) < -0.1f);
}

TEST_CASE ("Playing a slot by hand overrides the part slot", "[core][slots][play]")
{
    TwoSamples samples ("slot_lock_play");
    model::Project project;
    setTrackSlot (project, kRef, 0, 0);

    CHECK (samples.firstStep (project, false, 1) > 0.05f);
    CHECK (samples.firstStep (project, false, 2) < -0.1f);
}

TEST_CASE ("Sample locks edit the step and follow the part when removed", "[core][slots][edit]")
{
    model::Project project;
    setTrackSlot (project, kRef, 0, 4);
    CHECK (stepSlot (project, kRef, 0, 3) == 4);

    REQUIRE (setSampleLock (project, kRef, 0, 3, 127));
    CHECK (project.pattern (0, 0).step (0, 3).trig == model::TrigType::Sample);
    CHECK (stepSlot (project, kRef, 0, 3) == 127);
    CHECK (stepSlot (project, kRef, 0, -1) == 4);
    CHECK_FALSE (setSampleLock (project, kRef, 0, 3, recorderSlot (kNumRecorderSlots))); // après R10

    REQUIRE (setSampleLock (project, kRef, 0, 3, 4)); // le slot de la part : plus de verrou
    CHECK_FALSE (hasLocks (project, kRef, 0, 3));
    CHECK (project.pattern (0, 0).step (0, 3).trig == model::TrigType::Sample);
}

TEST_CASE ("Slots are a pool per list and loading never erases one", "[core][slots][edit]")
{
    model::Project project;
    CHECK (assignSample (project, kRef, 0, "a.wav") == 0);
    CHECK (assignSample (project, kRef, 0, "b.wav") == 1);
    CHECK (project.flexSample (0) == "a.wav");
    CHECK (project.flexSample (1) == "b.wav");

    // Un slot vide choisi à la main reçoit le prochain chargement.
    REQUIRE (setTrackSlot (project, kRef, 0, 40));
    CHECK (assignSample (project, kRef, 0, "c.wav") == 40);

    // Piste Static : l'autre liste.
    project.editPart (0, 0).track (1).machine = model::MachineType::Static;
    CHECK (usesStaticList (project, kRef, 1));
    CHECK (assignSample (project, kRef, 1, "long.wav") == 0);
    CHECK (project.staticSample (0) == "long.wav");
    CHECK (project.flexSample (0) == "a.wav");

    // Un slot vide désigné par un verrou n'est pas pris pour « libre ».
    model::Project other;
    REQUIRE (setSampleLock (other, kRef, 0, 0, 0));
    CHECK (assignSample (other, kRef, 1, "d.wav") == 1);
}

TEST_CASE ("Sample locks and static slots survive save and load", "[core][slots][format]")
{
    model::Project project;
    project.setStaticSample (127, "long.wav");
    project.setFlexSample (127, "hit.wav");
    REQUIRE (setSampleLock (project, kRef, 2, 7, 127));

    const auto result = model::loadProject (model::saveProject (project));
    REQUIRE (result.ok());
    const auto& loaded = result.project;

    CHECK (loaded.staticSample (127) == "long.wav");
    CHECK (loaded.flexSample (127) == "hit.wav");
    CHECK (stepSlot (loaded, kRef, 2, 7) == 127);
}

TEST_CASE ("Machine knob offers the static machine", "[core][slots][knobs]")
{
    for (const auto machine : { model::MachineType::Flex, model::MachineType::Static, model::MachineType::Thru,
                                model::MachineType::Neighbor, model::MachineType::Pickup })
        CHECK (knobToMachine (machineToKnob (machine)) == machine);
}
