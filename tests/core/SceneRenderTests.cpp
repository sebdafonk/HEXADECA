#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "AllocationTracker.h"
#include "SamplerTestSupport.h"
#include "SceneTestSupport.h"
#include "ReferenceFingerprint.h"

#include <decatrack/core/render/RenderCompare.h>
#include <decatrack/core/session/SceneEditing.h>

#include <memory>

// Scènes et crossfader dans le moteur (module 2.7).
using namespace decatrack;
using namespace decatrack::session;
using Catch::Approx;
using model::ParamId;
using test::renderScenes;

namespace
{
    constexpr int kA = model::kSceneSideA;
    constexpr int kB = model::kSceneSideB;

    struct Lock
    {
        ParamId id;
        float value;
    };

    // Réglages qui agissent sur la note, le filtre, l'EQ, les effets et un LFO.
    const Lock kSound[] = {
        { ParamId::Pitch, -5.0f },     { ParamId::Volume, 0.5f },  { ParamId::Pan, -0.4f },
        { ParamId::FilterType, 1.0f }, { ParamId::FilterFreq, 900.0f }, { ParamId::FilterReso, 0.6f },
        { ParamId::EqHighGain, -9.0f }, { ParamId::Fx1Type, 1.0f }, { ParamId::Fx1F, 0.4f },
        { ParamId::Lfo1Dest, 3.0f },   { ParamId::Lfo1Depth, 0.5f }, { ParamId::Lfo1Speed, 32.0f },
    };

    // Piste t sur le slot Flex 0, note tenue (Gate 64), trig Sample au pas 0.
    model::Project makeProject (int tracks = 1)
    {
        model::Project project;

        for (int t = 0; t < tracks; ++t)
        {
            auto& sound = project.editPart (0, 0).track (t);
            sound.machine = model::MachineType::Flex;
            sound.sampleSlot = 0;
            sound.setParam (ParamId::Gate, 64.0f);
            project.editPattern (0, 0).step (t, 0).trig = model::TrigType::Sample;
        }

        return project;
    }

    // Verrouille les réglages dans la scène posée sur un côté.
    void lockSide (model::Project& project, int side, int track, const Lock& lock)
    {
        setSceneLock (project, 0, 0, sideScene (project, 0, 0, side), track, lock.id, lock.value);
    }

    float left (const render::MultiChannelBuffer& out, std::int64_t frame) { return out.channel (0)[frame]; }

    render::MultiChannelBuffer makeNoise (std::int64_t frames)
    {
        render::MultiChannelBuffer buffer (1, frames);
        std::uint32_t seed = 27u;

        for (std::int64_t k = 0; k < frames; ++k)
        {
            seed = seed * 1664525u + 1013904223u;
            buffer.channel (0)[k] = static_cast<float> (static_cast<double> (seed >> 8) / 16777216.0 - 0.5);
        }

        return buffer;
    }
}

TEST_CASE ("Scenes without locks leave the render unchanged", "[core][scenes]")
{
    test::VoiceSampleFixture fixture ("scene_empty", makeNoise (48000), 48000);
    auto project = makeProject (2);
    const auto plain = test::renderSamplerProject (project, fixture, { 512 }, 0.5);

    assignScene (project, 0, 0, kA, 3);
    const auto moved = renderScenes (project, fixture, { 512 }, 0.5, { { 0, 0.3f }, { 6144, 1.0f } });
    CHECK (render::compareRenders (plain, moved).identical);
}

TEST_CASE ("Scene A and B sound like the same part settings at the ends", "[core][scenes]")
{
    test::VoiceSampleFixture fixture ("scene_ends", makeNoise (48000), 48000);

    for (const int side : { kA, kB })
    {
        auto scened = makeProject();
        auto direct = makeProject();

        for (const auto& lock : kSound)
        {
            lockSide (scened, side, 0, lock);
            direct.editPart (0, 0).track (0).setParam (lock.id, lock.value);
        }

        const float position = side == kA ? 0.0f : 1.0f;
        const auto expected = test::renderSamplerProject (direct, fixture, { 512 }, 0.5);
        const auto actual = renderScenes (scened, fixture, { 512 }, 0.5, { { 0, position } });
        CHECK (render::compareRenders (expected, actual).identical);

        // À l'autre bout, la part seule.
        const auto other = renderScenes (scened, fixture, { 512 }, 0.5, { { 0, 1.0f - position } });
        CHECK (render::compareRenders (test::renderSamplerProject (makeProject(), fixture, { 512 }, 0.5), other).identical);
    }
}

TEST_CASE ("Moving the crossfader changes a sounding note", "[core][scenes]")
{
    test::VoiceSampleFixture fixture ("scene_move", test::makeConstant (1, 96000, 0.5f), 48000);
    auto project = makeProject();
    lockSide (project, kA, 0, { ParamId::Volume, 1.0f });
    lockSide (project, kB, 0, { ParamId::Volume, 0.25f });

    const auto out = renderScenes (project, fixture, { 512 }, 0.5, { { 6144, 1.0f } });
    const float full = 0.5f * 0.70710678f;
    CHECK (left (out, 3000) == Approx (full));
    CHECK (left (out, 6100) == Approx (full));
    CHECK (left (out, 6144 + 480) < full * 0.8f); // rampe de 20 ms
    CHECK (left (out, 6144 + 480) > full * 0.4f);
    CHECK (left (out, 6144 + 2000) == Approx (full * 0.25f));
}

TEST_CASE ("P-locks win over scenes", "[core][scenes]")
{
    test::VoiceSampleFixture fixture ("scene_plock", test::makeConstant (1, 96000, 0.5f), 48000);
    auto project = makeProject();
    lockSide (project, kA, 0, { ParamId::Volume, 1.0f });
    lockSide (project, kB, 0, { ParamId::Volume, 0.25f });
    project.editPattern (0, 0).step (0, 0).setLock (ParamId::Volume, 0.6f);

    const auto out = renderScenes (project, fixture, { 512 }, 0.3, { { 6144, 1.0f } });
    CHECK (left (out, 3000) == Approx (0.6f * 0.5f * 0.70710678f));
    CHECK (left (out, 12000) == Approx (0.6f * 0.5f * 0.70710678f));
}

TEST_CASE ("Editing or muting a scene reaches the sounding note", "[core][scenes]")
{
    test::VoiceSampleFixture fixture ("scene_edit", test::makeConstant (1, 96000, 0.5f), 48000);
    auto project = makeProject();
    lockSide (project, kA, 0, { ParamId::Volume, 1.0f });
    auto edited = project;
    lockSide (edited, kA, 0, { ParamId::Volume, 0.5f });
    auto muted = edited;
    muted.sceneMute = { true, false };

    const auto out = renderScenes (project, fixture, { 512 }, 0.5, {}, { { 6144, edited }, { 12288, muted } });
    const float unit = 0.5f * 0.70710678f;
    CHECK (left (out, 3000) == Approx (unit));
    CHECK (left (out, 9000) == Approx (0.5f * unit));
    CHECK (left (out, 15000) == Approx (0.8f * unit)); // valeur de la part
}

TEST_CASE ("Scenes change the MIDI notes and the gate", "[core][scenes]")
{
    test::VoiceSampleFixture fixture ("scene_midi", test::makeConstant (1, 96000, 0.5f), 48000);
    auto project = makeProject();
    lockSide (project, kB, 0, { ParamId::Pitch, 7.0f });
    lockSide (project, kB, 0, { ParamId::Volume, 0.5f });
    lockSide (project, kB, 0, { ParamId::Gate, 2.0f });

    std::vector<seq::MidiEvent> events;
    renderScenes (project, fixture, { 512 }, 0.5, { { 0, 1.0f } }, {}, &events);
    REQUIRE (events.size() == 2);
    CHECK (events[0].note == 67);
    CHECK (events[0].velocity == 64);
    CHECK_FALSE (events[1].isNoteOn());
    CHECK (events[1].offset == 12000);
}

TEST_CASE ("Scene moves do not depend on the block size", "[core][scenes]")
{
    test::VoiceSampleFixture fixture ("scene_blocks", makeNoise (48000), 48000);
    auto project = makeProject (3);

    for (const auto& lock : kSound)
        lockSide (project, kB, 0, lock);

    lockSide (project, kA, 1, { ParamId::Fx2Type, 2.0f });
    lockSide (project, kB, 1, { ParamId::Fx2Type, 6.0f });
    lockSide (project, kB, 2, { ParamId::Pan, 1.0f });
    project.editPattern (0, 0).step (0, 2).trig = model::TrigType::Lock;
    project.editPattern (0, 0).step (0, 2).setLock (ParamId::FilterFreq, 3000.0f);
    project.editPattern (0, 0).step (1, 3).trig = model::TrigType::Sample;

    // Les deux découpages tombent sur 6000, 12000 et 18000.
    const std::vector<test::SceneMove> moves { { 6000, 1.0f }, { 12000, 0.3f }, { 18000, 0.0f } };
    const auto regular = renderScenes (project, fixture, { 1000 }, 0.5, moves);
    const auto irregular = renderScenes (project, fixture, { 1, 37, 462, 500 }, 0.5, moves);
    CHECK (render::compareRenders (regular, irregular).identical);
    CHECK_FALSE (render::compareRenders (regular, renderScenes (project, fixture, { 1000 }, 0.5)).identical);
}

TEST_CASE ("Scenes allocate nothing on the audio thread", "[core][scenes][rt]")
{
    test::VoiceSampleFixture fixture ("scene_alloc", makeNoise (48000), 48000);
    auto project = makeProject (3);

    for (int t = 0; t < 3; ++t)
        for (const auto& lock : kSound)
            lockSide (project, kB, t, lock);

    rt::SnapshotExchange<model::Project> projects;
    projects.publish (std::make_unique<model::Project> (project));
    render::SamplerProcessor sampler (projects, fixture.manager);
    render::OfflineRenderer renderer;
    render::RenderSettings settings;
    settings.seconds = 0.5;
    REQUIRE (renderer.prepare (settings, sampler));

    std::size_t allocations = 0;
    float position = 0.0f;
    bool more = true;

    while (more)
    {
        fixture.service();
        sampler.setCrossfader (position);
        position = position < 1.0f ? position + 0.05f : 0.0f;
        test::ScopedAllocationCounter counter;
        more = renderer.processNextBlock();
        allocations += counter.allocations();
    }

    CHECK (allocations == 0);
}

TEST_CASE ("Scene render matches its stored fingerprint", "[core][scenes][reference]")
{
    // Deux scènes sur quatre pistes et un crossfader qui bouge : même empreinte en Debug et Release.
    test::VoiceSampleFixture fixture ("scene_reference", makeNoise (48000), 48000);
    auto project = makeProject (4);

    for (const auto& lock : kSound)
    {
        lockSide (project, kA, 0, { lock.id, lock.value });
        lockSide (project, kB, 1, lock);
    }

    lockSide (project, kA, 0, { ParamId::FilterFreq, 200.0f });
    lockSide (project, kB, 0, { ParamId::FilterFreq, 8000.0f });
    lockSide (project, kA, 2, { ParamId::EqMidFreq, 300.0f });
    lockSide (project, kB, 2, { ParamId::EqMidFreq, 4000.0f });
    lockSide (project, kB, 2, { ParamId::EqMidGain, 12.0f });
    lockSide (project, kB, 3, { ParamId::Rate, 2.0f });
    lockSide (project, kB, 3, { ParamId::Pitch, 12.0f });

    const auto out = renderScenes (project, fixture, { 500 }, 0.75,
                                   { { 6000, 0.6f }, { 12000, 1.0f }, { 24000, 0.2f } });

    constexpr std::uint64_t kSceneFingerprint = 0xc39109ee3df2cd65ull; // valeur fixée au module 2.7
    INFO ("empreinte 0x" << std::hex << render::fingerprint (out));
    CHECK (test::referenceFingerprint (out) == kSceneFingerprint);
}
