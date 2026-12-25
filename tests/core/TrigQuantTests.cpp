#include <catch2/catch_test_macros.hpp>

#include "VoiceTestSupport.h"

#include <decatrack/core/render/SamplerProcessor.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

using namespace decatrack;
using namespace decatrack::test;

// TRIG QUANT du sample (2026-12-19) : une note jouee a la main part sur la prochaine frontiere.
namespace
{
    constexpr int kStep = 6000; // 48 kHz, 120 BPM, pas de double croche

    model::Project makeProject (int trigQuant)
    {
        model::Project project;
        auto& part = project.editPart (0, project.pattern (0, 0).partIndex);
        part.track (0).machine = model::MachineType::Flex;
        part.track (0).sampleSlot = 0;
        model::SampleSetup setup;
        setup.trigQuant = trigQuant;
        project.setSampleSetup (model::MachineType::Flex, 0, setup);
        return project;
    }

    struct Player
    {
        Player (const model::Project& project, VoiceSampleFixture& samples, bool playing, std::vector<int> blocks)
            : fixture (samples), sampler (projects, samples.manager), sizes (std::move (blocks))
        {
            projects.publish (std::make_unique<model::Project> (project));
            transport.prepare (48000.0);
            transport.setInternalTempo (120.0);
            transport.setInternalPlaying (playing);
            sampler.prepare (48000.0, 1024, 2);
        }

        void runTo (int frames)
        {
            while (static_cast<int> (left.size()) < frames)
            {
                const int n = sizes[next++ % sizes.size()];
                fixture.service();
                l.assign (static_cast<std::size_t> (n), 0.0f);
                r.assign (static_cast<std::size_t> (n), 0.0f);
                float* channels[] = { l.data(), r.data() };
                transport.beginBlock (nullptr, n);
                sampler.process (transport, { channels, 2, n });
                left.insert (left.end(), l.begin(), l.end());
            }
        }

        int firstSound (int from) const
        {
            for (int i = from; i < static_cast<int> (left.size()); ++i)
                if (std::abs (left[static_cast<std::size_t> (i)]) > 0.0005f)
                    return i;

            return -1;
        }

        VoiceSampleFixture& fixture;
        rt::SnapshotExchange<model::Project> projects;
        render::SamplerProcessor sampler;
        Transport transport;
        std::vector<int> sizes;
        std::size_t next = 0;
        std::vector<float> l, r, left;
    };

    constexpr int kFourSteps = 5; // 2 + index de 4 dans kTrigQuantSteps
}

TEST_CASE ("A played note waits for the TRIG QUANT boundary of its sample", "[core][play][trigquant]")
{
    REQUIRE (model::kTrigQuantSteps[kFourSteps - 2] == 4);
    VoiceSampleFixture fixture ("trigquant_steps", makeRamp (2, 48000), 48000);

    Player player (makeProject (kFourSteps), fixture, true, { 512 });
    player.runTo (2048);
    REQUIRE (player.sampler.playNote (0, 0));
    player.runTo (4 * kStep + 4096);

    CHECK (player.firstSound (0) >= 4 * kStep);
    CHECK (player.firstSound (0) < 4 * kStep + 200);
}

TEST_CASE ("A note released before its boundary still lasts the gate", "[core][play][trigquant]")
{
    VoiceSampleFixture fixture ("trigquant_release", makeRamp (2, 48000), 48000);

    Player player (makeProject (kFourSteps), fixture, true, { 512 });
    player.runTo (2048);
    REQUIRE (player.sampler.playNote (0, 0));
    REQUIRE (player.sampler.releaseNote (0));
    player.runTo (4 * kStep + 4 * kStep);

    const int start = player.firstSound (0);
    REQUIRE (start >= 4 * kStep);
    // Gate d'un pas : le son s'arrete bien avant la fin de la fenetre.
    CHECK (std::abs (player.left[static_cast<std::size_t> (start + 3 * kStep)]) < 0.0005f);
}

TEST_CASE ("TRIG QUANT is ignored when the transport is stopped or the sample is direct", "[core][play][trigquant]")
{
    VoiceSampleFixture fixture ("trigquant_direct", makeRamp (2, 48000), 48000);

    {
        Player player (makeProject (kFourSteps), fixture, false, { 512 });
        player.runTo (2048);
        REQUIRE (player.sampler.playNote (0, 0));
        player.runTo (4096);
        CHECK (player.firstSound (0) >= 2048);
        CHECK (player.firstSound (0) < 2048 + 600);
    }

    Player direct (makeProject (model::kTrigQuantDirect), fixture, true, { 512 });
    direct.runTo (2048);
    REQUIRE (direct.sampler.playNote (0, 0));
    direct.runTo (4096);
    CHECK (direct.firstSound (2048) < 2048 + 600);
}

TEST_CASE ("TRIG QUANT on the pattern length waits for the next pattern", "[core][play][trigquant]")
{
    VoiceSampleFixture fixture ("trigquant_pattern", makeRamp (2, 48000), 48000);

    Player player (makeProject (model::kTrigQuantPattern), fixture, true, { 512 });
    player.runTo (2048);
    REQUIRE (player.sampler.playNote (0, 0));
    player.runTo (16 * kStep + 4096);

    CHECK (player.firstSound (0) >= 16 * kStep);
    CHECK (player.firstSound (0) < 16 * kStep + 200);
}

TEST_CASE ("A stopped transport drops the pending note", "[core][play][trigquant]")
{
    VoiceSampleFixture fixture ("trigquant_stop", makeRamp (2, 48000), 48000);

    Player player (makeProject (kFourSteps), fixture, true, { 512 });
    player.runTo (2048);
    REQUIRE (player.sampler.playNote (0, 0));
    player.runTo (3072);
    player.transport.setInternalPlaying (false);
    player.runTo (8 * kStep);
    CHECK (player.firstSound (0) < 0);
}

TEST_CASE ("Deferred notes do not depend on the block size", "[core][play][trigquant]")
{
    VoiceSampleFixture fixture ("trigquant_blocks", makeRamp (2, 48000), 48000);
    const auto run = [&] (std::vector<int> blocks)
    {
        Player player (makeProject (kFourSteps), fixture, true, std::move (blocks));
        player.runTo (2048);
        REQUIRE (player.sampler.playNote (0, 7));
        player.runTo (6 * kStep);
        return player.left;
    };

    const auto whole = run ({ 512 });
    const auto odd = run ({ 256, 768 }); // la touche arrive au meme instant (2048)
    REQUIRE (whole.size() >= static_cast<std::size_t> (6 * kStep));
    REQUIRE (odd.size() >= static_cast<std::size_t> (6 * kStep));
    CHECK (std::equal (whole.begin(), whole.begin() + 6 * kStep, odd.begin()));
    CHECK (std::abs (whole[4 * kStep + 150]) > 0.0f);
}
