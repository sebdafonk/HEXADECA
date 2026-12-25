#include <catch2/catch_test_macros.hpp>

#include "AllocationTracker.h"
#include "VoiceTestSupport.h"

#include <decatrack/core/render/SamplerProcessor.h>
#include <decatrack/core/session/LockEditing.h>
#include <decatrack/core/session/PatternEditing.h>

#include <cmath>
#include <memory>
#include <vector>

using namespace decatrack;
using namespace decatrack::test;
using model::ParamId;

// Jeu en direct des touches CHROM et SLICE (SamplerProcessor::playNote).
namespace
{
    constexpr int kBlock = 512;
    constexpr int kTotal = 24 * kBlock; // un pas = 6000 échantillons (48 kHz, 120 BPM)

    model::Project makeProject()
    {
        model::Project project;
        auto& part = project.editPart (0, project.pattern (0, 0).partIndex);
        part.track (0).machine = model::MachineType::Flex;
        part.track (0).sampleSlot = 0;
        return project;
    }

    // Moteur piloté bloc par bloc, transport à l'arrêt ou en lecture ; garde le canal gauche du mix.
    struct Player
    {
        Player (const model::Project& project, VoiceSampleFixture& samples, bool playing = false)
            : fixture (samples), sampler (projects, samples.manager)
        {
            projects.publish (std::make_unique<model::Project> (project));
            transport.prepare (48000.0);
            transport.setInternalTempo (120.0);
            transport.setInternalPlaying (playing);
            sampler.prepare (48000.0, kBlock, 2);
            left.reserve (kTotal);
        }

        void block()
        {
            fixture.service();
            l.assign (kBlock, 0.0f);
            r.assign (kBlock, 0.0f);
            float* channels[] = { l.data(), r.data() };
            transport.beginBlock (nullptr, kBlock);
            sampler.process (transport, { channels, 2, kBlock });
            left.insert (left.end(), l.begin(), l.end());
        }

        void runTo (int frames)
        {
            while (static_cast<int> (left.size()) < frames)
                block();
        }

        float peak (int from, int to) const
        {
            float result = 0.0f;

            for (int i = from; i < to; ++i)
                result = std::max (result, std::abs (left[static_cast<std::size_t> (i)]));

            return result;
        }

        VoiceSampleFixture& fixture;
        rt::SnapshotExchange<model::Project> projects;
        render::SamplerProcessor sampler;
        Transport transport;
        std::vector<float> l, r, left;
    };

    // Le même son joué par le séquenceur : un trig au pas 1 de T1, avec un p-lock facultatif.
    std::vector<float> renderTrig (model::Project project, VoiceSampleFixture& fixture, ParamId id, float value)
    {
        session::toggleTrig (project, { 0, 0 }, 0, 0);
        session::setStepLock (project, { 0, 0 }, 0, 0, id, value);

        // Un seul trig : la lecture s'arrête avant que le pattern ne recommence.
        Player player (project, fixture, true);
        player.runTo (kTotal);
        return player.left;
    }
}

TEST_CASE ("Played note sounds like a locked trig and lasts the gate", "[core][play][render]")
{
    VoiceSampleFixture fixture ("play_pitch", makeRamp (2, 48000), 48000);
    const auto project = makeProject();
    const auto expected = renderTrig (project, fixture, ParamId::Pitch, 12.0f);

    Player player (project, fixture);
    REQUIRE (player.sampler.playNote (0, 12));
    REQUIRE (player.sampler.releaseNote (0)); // clic bref : la note dure quand même le Gate
    player.runTo (kTotal);

    CHECK (player.peak (100, 5000) > 0.01f);
    CHECK (player.left == expected);
    CHECK (player.sampler.midiOutput().size() == 0);
}

TEST_CASE ("Played note goes beyond the Pitch range", "[core][play][render]")
{
    VoiceSampleFixture fixture ("play_high", makeRamp (2, 48000), 48000);

    // Position lue de la rampe : une octave de plus, deux fois plus loin au même instant.
    const auto read = [&] (int semitones)
    {
        Player player (makeProject(), fixture);
        REQUIRE (player.sampler.playNote (0, semitones));
        player.runTo (4 * kBlock);
        return player.left[1000];
    };

    const float two = read (24);
    REQUIRE (two > 0.01f);
    CHECK (std::abs (read (36) - 2.0f * two) < 0.02f * two);
}

TEST_CASE ("Played note is held until the key is released", "[core][play][render]")
{
    VoiceSampleFixture fixture ("play_hold", makeRamp (2, 48000), 48000);
    Player player (makeProject(), fixture);

    CHECK (player.sampler.soundingTracks() == 0);
    REQUIRE (player.sampler.playNote (0, 0));
    player.runTo (20 * kBlock); // bien après le Gate (6000)
    CHECK (player.peak (9000, 10000) > 0.01f);
    CHECK (player.sampler.soundingTracks() == 1u); // T1 seule

    REQUIRE (player.sampler.releaseNote (0));
    player.runTo (kTotal);
    CHECK (player.peak (22 * kBlock, kTotal) == 0.0f);
    CHECK (player.sampler.soundingTracks() == 0);
}

TEST_CASE ("Played slice sounds like a slice lock", "[core][play][slice]")
{
    VoiceSampleFixture fixture ("play_slice", makeRamp (2, 48000), 48000);
    auto project = makeProject();
    project.setSampleSetup (model::MachineType::Flex, 0, { 4, 0.0f });
    const auto expected = renderTrig (project, fixture, ParamId::Slice, 3.0f);

    Player player (project, fixture);
    REQUIRE (player.sampler.playNote (0, 0, 3));
    REQUIRE (player.sampler.releaseNote (0));
    player.runTo (kTotal);

    CHECK (player.peak (100, 5000) > 0.2f); // la slice 3 commence au milieu de la rampe
    CHECK (player.left == expected);
}

TEST_CASE ("Sequencer trig takes over a played note", "[core][play][render]")
{
    VoiceSampleFixture fixture ("play_takeover", makeRamp (2, 48000), 48000);
    auto project = makeProject();
    session::toggleTrig (project, { 0, 0 }, 0, 1); // pas 2 : 6000..12000

    Player alone (project, fixture, true);
    alone.runTo (kTotal);

    Player player (project, fixture, true);
    REQUIRE (player.sampler.playNote (0, 7));
    player.runTo (14 * kBlock);
    REQUIRE (player.sampler.releaseNote (0)); // ne coupe pas la note du séquenceur
    player.runTo (kTotal);

    CHECK (alone.peak (8000, 11000) > 0.01f);

    for (int i = 6500; i < kTotal; ++i)
        REQUIRE (player.left[static_cast<std::size_t> (i)] == alone.left[static_cast<std::size_t> (i)]);
}

TEST_CASE ("Playing ignores empty and live tracks and does not allocate", "[core][play][rt]")
{
    VoiceSampleFixture fixture ("play_rt", makeRamp (2, 48000), 48000);
    auto project = makeProject();
    auto& part = project.editPart (0, project.pattern (0, 0).partIndex);
    part.track (2).machine = model::MachineType::Thru;

    Player player (project, fixture);
    CHECK_FALSE (player.sampler.playNote (-1, 0));
    CHECK_FALSE (player.sampler.playNote (kNumTracks, 0));
    CHECK_FALSE (player.sampler.releaseNote (kNumTracks));
    player.block();

    REQUIRE (player.sampler.playNote (1, 0)); // sans sample
    REQUIRE (player.sampler.playNote (2, 0)); // Thru
    player.block();
    CHECK (player.sampler.notesStarted() == 0);

    player.l.assign (kBlock, 0.0f);
    player.r.assign (kBlock, 0.0f);
    float* channels[] = { player.l.data(), player.r.data() };
    const ScopedAllocationCounter counter;

    player.sampler.playNote (0, -5, 2);
    player.transport.beginBlock (nullptr, kBlock);
    player.sampler.process (player.transport, { channels, 2, kBlock });
    player.sampler.releaseNote (0);
    player.transport.beginBlock (nullptr, kBlock);
    player.sampler.process (player.transport, { channels, 2, kBlock });

    CHECK (counter.allocations() == 0);
    CHECK (player.sampler.notesStarted() == 1);
}
