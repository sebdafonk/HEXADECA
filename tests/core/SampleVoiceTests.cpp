#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "AllocationTracker.h"
#include "VoiceTestSupport.h"

#include <decatrack/core/voice/TrackVoice.h>

#include <cmath>

using namespace decatrack;
using namespace decatrack::voice;
using Catch::Matchers::WithinAbs;

namespace
{
    constexpr double kHostRate = 48000.0;
    constexpr int kDeclick = 96; // 2 ms à 48 kHz

    // Pan à gauche et volume 1 : la sortie gauche est exactement le signal interpolé.
    NoteParams plainNote()
    {
        NoteParams p;
        p.pan = -1.0f;
        p.volume = 1.0f;
        p.releaseMs = 0.0;
        return p;
    }

    SampleVoice makeVoice (test::VoiceSampleFixture& fixture, int stream = 0)
    {
        SampleVoice voice;
        voice.prepare (kHostRate, &fixture.manager.stream (stream));
        return voice;
    }
}

TEST_CASE ("Sample voice playback rate follows file rate and pitch", "[core][voice]")
{
    test::VoiceSampleFixture fixture ("voice_rate", test::makeRamp (1, 200000), 44100);

    for (const double pitch : { 0.0, 12.0, -12.0, 7.0, 0.5, -19.0 })
    {
        auto voice = makeVoice (fixture);
        auto note = plainNote();
        note.pitch = pitch;
        REQUIRE (voice.start (*fixture.slots, SourceKind::Flex, 0, note));

        const double step = 44100.0 / kHostRate * std::pow (2.0, pitch / 12.0);
        CHECK_THAT (voice.increment(), WithinAbs (step, 1e-12));

        const auto out = test::renderVoice (fixture, voice, 4000, 512);

        // La rampe vaut position / 65536 : la sortie donne la position de lecture (après les
        // premières trames, où la trame -1 vaut 0 et non la rampe prolongée).
        for (int n = 10; n < 4000; n += 97)
            REQUIRE_THAT (out.left[static_cast<std::size_t> (n)] * 65536.0, WithinAbs (n * step, 2e-3 * (1 + n * step / 1000)));
    }
}

TEST_CASE ("Sample voice plays the start and length zone then stops", "[core][voice]")
{
    constexpr std::int64_t frames = 40000;
    test::VoiceSampleFixture fixture ("voice_zone", test::makeRamp (2, frames), 48000);

    auto voice = makeVoice (fixture);
    auto note = plainNote();
    note.pan = 0.0f;
    note.start = 0.25;
    note.length = 0.5;
    REQUIRE (voice.start (*fixture.slots, SourceKind::Flex, 0, note));
    CHECK (voice.zoneFrames() == frames / 2);

    const auto out = test::renderVoice (fixture, voice, 30000, 333);
    const float gain = constantPowerPan (0.0f).left;

    CHECK (out.left[0] == static_cast<float> (10000.0 / 65536.0) * gain);
    CHECK (out.right[0] == static_cast<float> (-10000.0 / 65536.0) * gain);
    CHECK (out.left[5000] == static_cast<float> (15000.0 / 65536.0) * gain);

    // Le dernier échantillon de la zone est atténué par le fondu de fin, puis silence.
    const auto last = static_cast<std::size_t> (frames / 2 - 1);
    CHECK (out.left[last] > 0.0f);
    CHECK (out.left[last] < out.left[last - kDeclick]);

    for (std::size_t i = last + 1; i < out.left.size(); ++i)
        REQUIRE (out.left[i] == 0.0f);

    CHECK_FALSE (voice.isActive());

    // Une zone au-delà de la fin du sample s'arrête à la fin du sample.
    note.start = 0.9;
    note.length = 0.5;
    REQUIRE (voice.start (*fixture.slots, SourceKind::Flex, 0, note));
    CHECK (voice.zoneFrames() == frames / 10);

    note.length = 0.0;
    CHECK_FALSE (voice.start (*fixture.slots, SourceKind::Flex, 0, note));
    CHECK_FALSE (voice.start (*fixture.slots, SourceKind::Flex, 5, plainNote())); // slot vide
}

TEST_CASE ("Sample voice loops forward over the zone", "[core][voice]")
{
    constexpr std::int64_t frames = 10000;
    test::VoiceSampleFixture fixture ("voice_loop", test::makeRamp (1, frames), 48000);

    for (const auto kind : { SourceKind::Flex, SourceKind::Static })
    {
        auto voice = makeVoice (fixture);
        auto note = plainNote();
        note.start = 0.1;   // trame 1000
        note.length = 0.25; // 2500 trames
        note.loop = true;
        REQUIRE (voice.start (*fixture.slots, kind, 0, note));

        const auto out = test::renderVoice (fixture, voice, 12000, 256);

        // Vitesse 1 : chaque échantillon tombe sur une trame, sans interpolation.
        for (std::size_t n = 0; n < out.left.size(); ++n)
            REQUIRE (out.left[n] == static_cast<float> (static_cast<double> (1000 + n % 2500) / 65536.0));

        CHECK (voice.isActive());
    }

    CHECK (fixture.underruns() == 0);
}

TEST_CASE ("Sample voice envelope shapes the output", "[core][voice][adsr]")
{
    test::VoiceSampleFixture fixture ("voice_env", test::makeConstant (1, 48000, 0.5f), 48000);

    auto voice = makeVoice (fixture);
    auto note = plainNote();
    note.attackMs = 10.0;  // 480
    note.decayMs = 20.0;   // 960
    note.sustain = 0.5;
    note.releaseMs = 5.0;  // 240
    note.gateSamples = 3000;
    REQUIRE (voice.start (*fixture.slots, SourceKind::Flex, 0, note));

    const auto out = test::renderVoice (fixture, voice, 6000, 100);

    CHECK (out.left[0] == 0.0f);
    CHECK (out.left[240] == static_cast<float> (240.0 / 480.0) * 0.5f);
    CHECK (out.left[480] == 0.5f);
    CHECK (out.left[480 + 960] == 0.25f);
    CHECK (out.left[2999] == 0.25f);   // sustain jusqu'au gate
    CHECK (out.left[3000] == 0.25f);   // la release part du niveau courant
    CHECK (out.left[3001] < 0.25f);
    CHECK (out.left[3000 + 239] > 0.0f);

    for (std::size_t i = 3000 + 240; i < out.left.size(); ++i)
        REQUIRE (out.left[i] == 0.0f);

    CHECK_FALSE (voice.isActive());
}

TEST_CASE ("Track voice retrigger fades the previous note without a click", "[core][voice]")
{
    test::VoiceSampleFixture fixture ("voice_retrig", test::makeConstant (1, 48000, 0.5f), 48000);

    TrackVoice track;
    track.prepare (kHostRate, { &fixture.manager.stream (0), &fixture.manager.stream (1) });

    std::vector<float> left (3000, 0.0f), right (3000, 0.0f);
    REQUIRE (track.trigger (*fixture.slots, SourceKind::Flex, 0, plainNote()));
    track.render (*fixture.slots, left.data(), right.data(), 1000);

    // Nouvelle note muette : on n'entend que la fin de l'ancienne.
    auto silent = plainNote();
    silent.volume = 0.0f;
    REQUIRE (track.trigger (*fixture.slots, SourceKind::Flex, 0, silent));
    CHECK (track.currentVoice() == 1);
    track.render (*fixture.slots, left.data() + 1000, right.data() + 1000, 2000);

    CHECK (left[999] == 0.5f);
    CHECK (left[1000] == 0.5f);

    for (int i = 1; i <= kDeclick; ++i)
    {
        const auto at = static_cast<std::size_t> (1000 + i);
        REQUIRE (left[at] < left[at - 1]);
        REQUIRE (left[at - 1] - left[at] <= 0.5f / kDeclick + 1e-6f);
    }

    for (std::size_t i = 1000 + kDeclick + 1; i < left.size(); ++i)
        REQUIRE (left[i] == 0.0f);

    CHECK_FALSE (track.voice (0).isActive());
    CHECK (track.voice (1).isActive());
}

TEST_CASE ("Sample voice output does not depend on block size", "[core][voice]")
{
    test::VoiceSampleFixture fixture ("voice_blocks", test::makeRamp (2, 30000), 44100);

    auto note = plainNote();
    note.pitch = 3.3;
    note.pan = 0.3f;
    note.start = 0.2;
    note.length = 0.3;
    note.loop = true;
    note.attackMs = 3.0;
    note.decayMs = 40.0;
    note.sustain = 0.6;
    note.releaseMs = 25.0;
    note.gateSamples = 7000;

    for (const auto kind : { SourceKind::Flex, SourceKind::Static })
    {
        test::StereoOut reference;

        for (const int block : { 1, 7, 64, 333, 4096 })
        {
            auto voice = makeVoice (fixture);
            REQUIRE (voice.start (*fixture.slots, kind, 0, note));
            const auto out = test::renderVoice (fixture, voice, 10000, block);

            if (reference.left.empty())
                reference = out;
            else
            {
                REQUIRE (out.left == reference.left);
                REQUIRE (out.right == reference.right);
            }
        }
    }

    CHECK (fixture.underruns() == 0);
}

TEST_CASE ("Static voice output equals flex voice output", "[core][voice][stream]")
{
    // Petit preload : la lecture passe par les blocs du disque, boucle comprise.
    test::VoiceSampleFixture fixture ("voice_static", test::makeRamp (2, 60000), 44100, 4000);

    for (const bool loop : { false, true })
    {
        auto note = plainNote();
        note.pitch = 5.0;
        note.pan = -0.4f;
        note.start = 0.01;
        note.length = loop ? 0.2 : 0.9;
        note.loop = loop;

        auto flexVoice = makeVoice (fixture, 0);
        auto staticVoice = makeVoice (fixture, 1);
        REQUIRE (flexVoice.start (*fixture.slots, SourceKind::Flex, 0, note));
        REQUIRE (staticVoice.start (*fixture.slots, SourceKind::Static, 0, note));

        const auto flex = test::renderVoice (fixture, flexVoice, 40000, 512);
        const auto stat = test::renderVoice (fixture, staticVoice, 40000, 512);

        REQUIRE (stat.left == flex.left);
        REQUIRE (stat.right == flex.right);
    }

    CHECK (fixture.underruns() == 0);
}

TEST_CASE ("Sample voice starts and renders without allocating", "[core][voice][realtime]")
{
    test::VoiceSampleFixture fixture ("voice_alloc", test::makeRamp (2, 20000), 44100, 2000);
    std::vector<float> left (512), right (512);

    auto note = plainNote();
    note.loop = true;
    note.length = 0.3;
    note.gateSamples = 3000;

    for (const auto kind : { SourceKind::Flex, SourceKind::Static })
    {
        TrackVoice track;
        track.prepare (kHostRate, { &fixture.manager.stream (0), &fixture.manager.stream (1) });
        std::size_t allocations = 0;

        for (int block = 0; block < 40; ++block)
        {
            {
                test::ScopedAllocationCounter counter;

                if (block % 9 == 0)
                    track.trigger (*fixture.slots, kind, 0, note);

                track.render (*fixture.slots, left.data(), right.data(), 512);
                allocations += counter.allocations();
            }

            fixture.service();
        }

        CHECK (allocations == 0);
    }
}
