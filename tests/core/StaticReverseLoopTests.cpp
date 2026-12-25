#include <catch2/catch_test_macros.hpp>

#include "AllocationTracker.h"
#include "SamplerTestSupport.h"
#include "ReferenceFingerprint.h"

#include <decatrack/core/render/RenderCompare.h>

#include <algorithm>
#include <cstdint>
#include <vector>

// Module 2e : machine Static à l'envers et point de boucle en Static.
using namespace decatrack;
using model::ParamId;

namespace
{
    // Bruit déterministe (xorshift) : une trame lue au mauvais endroit se voit tout de suite.
    render::MultiChannelBuffer noise (std::int64_t frames)
    {
        render::MultiChannelBuffer buffer (2, frames);
        std::uint32_t state = 0x1234567u;

        for (std::int64_t i = 0; i < frames; ++i)
            for (int c = 0; c < 2; ++c)
            {
                state ^= state << 13;
                state ^= state >> 17;
                state ^= state << 5;
                buffer.channel (c)[i] = static_cast<float> (static_cast<int> (state >> 16) - 32768) / 65536.0f;
            }

        return buffer;
    }

    voice::NoteParams note()
    {
        voice::NoteParams p;
        p.pan = -1.0f;
        p.releaseMs = 0.0;
        return p;
    }

    voice::NoteParams reverseLoop (float loopPoint, bool pingPong = false)
    {
        auto p = note();
        p.rateReverse = true;
        p.loop = true;
        p.loopPoint = loopPoint;
        p.pingPong = pingPong;
        return p;
    }

    test::StereoOut play (test::VoiceSampleFixture& fixture, voice::SourceKind kind, const voice::NoteParams& params,
                          int total, int blockSize)
    {
        voice::SampleVoice voice;
        voice.prepare (48000.0, &fixture.manager.stream (0));
        REQUIRE (voice.start (*fixture.slots, kind, 0, params));
        auto out = test::renderVoice (fixture, voice, total, blockSize);
        voice.stop();
        fixture.service();
        return out;
    }

    // Première trame différente à partir de from, ou -1.
    std::int64_t firstDifference (const test::StereoOut& a, const test::StereoOut& b, std::size_t from = 0)
    {
        for (std::size_t i = from; i < a.left.size(); ++i)
            if (a.left[i] != b.left[i] || a.right[i] != b.right[i])
                return static_cast<std::int64_t> (i);

        return -1;
    }

    constexpr std::int64_t kFrames = 60000, kPreload = 8192;
}

TEST_CASE ("Reverse and loop point play the same frames on flex and static", "[core][voice][staticloop]")
{
    test::VoiceSampleFixture fixture ("static_reverse_ramp", test::makeRamp (1, 1000), 48000, 300);
    const auto frame = [] (const test::StereoOut& out, int i) { return out.left[static_cast<std::size_t> (i)] * 65536.0f; };

    for (const auto kind : { voice::SourceKind::Flex, voice::SourceKind::Static })
    {
        INFO ("static " << (kind == voice::SourceKind::Static));

        // À l'envers : de la fin au point de boucle (trame 600), puis de nouveau de la fin à ce point.
        auto out = play (fixture, kind, reverseLoop (0.6f), 1300, 64);
        CHECK (frame (out, 10) == 989.0f);
        CHECK (frame (out, 399) == 600.0f);
        CHECK (frame (out, 400) == 999.0f);
        CHECK (frame (out, 799) == 600.0f);
        CHECK (frame (out, 810) == 989.0f);

        // Aller-retour à l'envers : fin -> point, puis point -> fin.
        out = play (fixture, kind, reverseLoop (0.6f, true), 1300, 64);
        CHECK (frame (out, 399) == 600.0f);
        CHECK (frame (out, 400) == 600.0f);
        CHECK (frame (out, 500) == 700.0f);
        CHECK (frame (out, 799) == 999.0f);
        CHECK (frame (out, 900) == 899.0f);

        // Vers l'avant : du début à la fin, puis du point de boucle à la fin.
        auto forward = note();
        forward.loop = true;
        forward.loopPoint = 0.6f;
        out = play (fixture, kind, forward, 1500, 64);
        CHECK (frame (out, 999) == 999.0f);
        CHECK (frame (out, 1000) == 600.0f);
        CHECK (frame (out, 1400) == 600.0f);

        // Sans boucle, le point de boucle est ignoré : de la fin au début, puis silence.
        auto once = reverseLoop (0.6f);
        once.loop = false;
        out = play (fixture, kind, once, 1100, 64);
        CHECK (frame (out, 399) == 600.0f);
        CHECK (frame (out, 500) == 499.0f);
        CHECK (frame (out, 1050) == 0.0f);

        // Point de boucle au bout de la zone : à l'envers, toute la zone boucle.
        out = play (fixture, kind, reverseLoop (1.0f), 1300, 64);
        CHECK (frame (out, 999) == 0.0f);
        CHECK (frame (out, 1000) == 999.0f);
    }

    CHECK (fixture.underruns() == 0); // 300 trames en mémoire à chaque bout, le milieu vient du disque
}

TEST_CASE ("Static voices equal flex voices in reverse and in loops", "[core][voice][staticloop]")
{
    test::VoiceSampleFixture fixture ("static_reverse_equal", noise (kFrames), 48000, kPreload);

    struct Case { const char* name; voice::NoteParams params; };
    std::vector<Case> cases;

    auto p = note();
    p.rateReverse = true;
    cases.push_back ({ "reverse", p });

    p = note();
    p.loop = true;
    p.loopPoint = 0.5f;
    cases.push_back ({ "loop point", p });
    cases.push_back ({ "reverse loop point", reverseLoop (0.5f) });
    cases.push_back ({ "reverse whole loop", reverseLoop (-1.0f) });

    p.pingPong = true;
    cases.push_back ({ "ping-pong", p });
    cases.push_back ({ "reverse ping-pong", reverseLoop (0.75f, true) });

    p = note();
    p.rateReverse = true;
    p.trimEnd = 0.95; // fin de zone dans la fin préchargée
    cases.push_back ({ "reverse trim", p });

    p = reverseLoop (0.3f);
    p.pitch = 7.0;
    cases.push_back ({ "reverse loop pitched", p });

    p = reverseLoop (0.4f);
    p.stretch = true;
    p.rate = 0.5;
    cases.push_back ({ "reverse stretched", p });

    p = note();
    p.loop = true;
    p.stretch = true;
    p.pitch = -5.0;
    p.loopPoint = 0.9f;
    cases.push_back ({ "stretched loop", p });

    for (const auto& c : cases)
    {
        const auto flex = play (fixture, voice::SourceKind::Flex, c.params, 150000, 512);

        for (const int blockSize : { 1, 37, 512, 2048 })
        {
            INFO (c.name << ", blocks of " << blockSize);
            const auto before = fixture.underruns();
            const auto stat = play (fixture, voice::SourceKind::Static, c.params, 150000, blockSize);
            CHECK (firstDifference (flex, stat) == -1);
            CHECK (fixture.underruns() == before);
        }
    }
}

TEST_CASE ("A static zone away from the preload loops without any gap", "[core][voice][staticloop]")
{
    test::VoiceSampleFixture fixture ("static_middle_loop", noise (kFrames), 48000, 1000);
    constexpr int block = 256;

    struct Zone { const char* name; std::int64_t start, length; bool reverse; float loopPoint; bool pingPong; };

    for (const auto& z : { Zone { "loop", 20000, 3000, false, -1.0f, false },
                           Zone { "reverse loop", 20000, 3000, true, -1.0f, false },
                           Zone { "reverse loop point", 30000, 9000, true, 0.55f, false },
                           Zone { "ping-pong", 30000, 700, false, -1.0f, true },
                           Zone { "three frames", 30000, 3, false, -1.0f, false },
                           Zone { "across disk chunks", 8190, 5, true, -1.0f, false },
                           Zone { "long zone", 10000, 40000, true, -1.0f, false } })
    {
        INFO (z.name);
        auto p = note();
        p.slice = 0; // slice libre
        p.sliceCount = 1;
        p.sliceStart = static_cast<float> (static_cast<double> (z.start) / kFrames);
        p.sliceEnd = static_cast<float> (static_cast<double> (z.start + z.length) / kFrames);
        p.sliceLoop = z.loopPoint;
        p.reverse = z.reverse;
        p.loop = true;
        p.pingPong = z.pingPong;

        const auto flex = play (fixture, voice::SourceKind::Flex, p, 100000, block);
        const auto before = fixture.underruns();
        const auto stat = play (fixture, voice::SourceKind::Static, p, 100000, block);

        // Seul le départ attend le disque (le premier bloc) ; ensuite plus un seul trou.
        CHECK (fixture.underruns() - before <= 2 * block);
        CHECK (firstDifference (flex, stat, 3 * block) == -1);
    }
}

TEST_CASE ("Static reverse and loop render does not allocate", "[core][voice][staticloop]")
{
    test::VoiceSampleFixture fixture ("static_reverse_alloc", noise (kFrames), 48000, kPreload);
    voice::SampleVoice voice;
    voice.prepare (48000.0, &fixture.manager.stream (0));
    std::vector<float> left (512), right (512);
    std::size_t allocations = 0;

    for (int i = 0; i < 400; ++i)
    {
        {
            test::ScopedAllocationCounter counter;

            if (i % 130 == 0)
                REQUIRE (voice.start (*fixture.slots, voice::SourceKind::Static, 0, reverseLoop (0.5f, true)));

            voice.render (*fixture.slots, left.data(), right.data(), 512);
            allocations += counter.allocations();
        }
        fixture.service();
    }

    CHECK (allocations == 0);
    CHECK (voice.playhead().active);
    CHECK (voice.playhead().streamed);
    CHECK (fixture.underruns() == 0);
}

TEST_CASE ("Static reverse and loop render matches its stored fingerprint", "[core][staticloop][reference]")
{
    test::VoiceSampleFixture fixture ("static_reverse_reference", noise (96000), 48000, kPreload);
    model::Project project;

    model::SampleSetup setup;
    setup.loopPoint = 0.5f;
    setup.loopMode = model::LoopMode::PingPong;
    setup.trimEnd = 0.98f;
    project.setSampleSetup (model::MachineType::Static, 0, setup);
    project.setSampleSetup (model::MachineType::Flex, 0, setup);

    // T1 : boucle avant ; T2 : à l'envers ; T3 : boucle du sample (aller-retour), à l'envers.
    constexpr float loops[] = { 1.0f, 1.0f, 2.0f }, rates[] = { 1.0f, -1.0f, -1.0f }, pans[] = { -1.0f, 1.0f, 0.0f };
    auto& pattern = project.editPattern (0, 0);

    for (int t = 0; t < 3; ++t)
    {
        auto& sound = project.editPart (0, project.pattern (0, 0).partIndex).track (t);
        sound.machine = model::MachineType::Static;
        sound.sampleSlot = 0;
        sound.setParam (ParamId::Loop, loops[t]);
        sound.setParam (ParamId::Rate, rates[t]);
        sound.setParam (ParamId::Pan, pans[t]);
        sound.setParam (ParamId::Volume, 0.5f);
        sound.setParam (ParamId::Gate, model::paramInfo (ParamId::Gate).maxValue);
        pattern.step (t, t).trig = model::TrigType::Sample;
    }

    const auto out = test::renderSamplerProject (project, fixture, { 512 }, 4.0);
    const auto blocks = test::renderSamplerProject (project, fixture, { 1, 37, 4096, 100, 3 }, 4.0);
    CHECK (render::compareRenders (out, blocks).identical);
    CHECK (fixture.underruns() == 0);

    auto flexProject = project;

    for (int t = 0; t < 3; ++t)
        flexProject.editPart (0, flexProject.pattern (0, 0).partIndex).track (t).machine = model::MachineType::Flex;

    CHECK (render::compareRenders (out, test::renderSamplerProject (flexProject, fixture, { 512 }, 4.0)).identical);

    constexpr std::uint64_t kStaticLoopFingerprint = 0x9565854e2c57e937ull; // valeur fixée au module 2e
    INFO ("empreinte 0x" << std::hex << render::fingerprint (out));
    CHECK (test::referenceFingerprint (out) == kStaticLoopFingerprint);
}
