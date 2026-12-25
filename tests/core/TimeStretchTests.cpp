#include <catch2/catch_test_macros.hpp>

#include "AllocationTracker.h"
#include "SamplerTestSupport.h"
#include "VoiceTestSupport.h"

#include <decatrack/core/render/RenderCompare.h>
#include <decatrack/core/voice/SampleVoice.h>

#include <cmath>

using namespace decatrack;
using namespace decatrack::voice;

namespace
{
    constexpr double kHostRate = 48000.0;
    constexpr std::int64_t kFrames = 24000; // 0,5 s à 48 kHz

    // Sinus de 480 Hz (100 trames par période), mono.
    render::MultiChannelBuffer makeSine()
    {
        render::MultiChannelBuffer buffer (1, kFrames);

        for (std::int64_t k = 0; k < kFrames; ++k)
            buffer.channel (0)[k] = static_cast<float> (0.5 * std::sin (2.0 * 3.14159265358979323846 * static_cast<double> (k) / 100.0));

        return buffer;
    }

    NoteParams stretchNote (double pitch, double rate)
    {
        NoteParams p;
        p.pan = -1.0f;
        p.releaseMs = 0.0;
        p.stretch = true;
        p.pitch = pitch;
        p.rate = rate;
        return p;
    }

    // Fréquence (Hz) d'après les passages par zéro montants de [from, to).
    double frequency (const std::vector<float>& x, int from, int to)
    {
        int crossings = 0;

        for (int i = from + 1; i < to; ++i)
            if (x[static_cast<std::size_t> (i - 1)] <= 0.0f && x[static_cast<std::size_t> (i)] > 0.0f)
                ++crossings;

        return crossings * kHostRate / (to - from);
    }

    // Dernier échantillon non nul + 1.
    int soundingLength (const std::vector<float>& x)
    {
        for (int i = static_cast<int> (x.size()); --i >= 0;)
            if (x[static_cast<std::size_t> (i)] != 0.0f)
                return i + 1;

        return 0;
    }

    // Rendu d'une note ; noteLength : durée de la note (échantillons joués jusqu'à son arrêt).
    struct Played : test::StereoOut
    {
        std::int64_t noteLength = 0;
    };

    Played play (test::VoiceSampleFixture& fixture, SourceKind kind, const NoteParams& note, int total, int block)
    {
        SampleVoice voice;
        voice.prepare (kHostRate, &fixture.manager.stream (0));
        REQUIRE (voice.start (*fixture.slots, kind, 0, note));
        Played result { test::renderVoice (fixture, voice, total, block) };
        result.noteLength = voice.isActive() ? -1 : voice.samplesSinceStart();
        return result;
    }

    // Les derniers grains lisent en avance de la note : ils atteignent la fin de la zone (silence)
    // au plus une période de grain avant elle.
    bool soundsUntilNearEnd (const std::vector<float>& x, std::int64_t noteLength)
    {
        const auto sounding = soundingLength (x);
        return sounding <= noteLength && sounding >= noteLength - 1920;
    }
}

TEST_CASE ("Time stretch at neutral settings matches direct playback", "[core][stretch][voice]")
{
    test::VoiceSampleFixture fixture ("stretch_neutral", makeSine(), 48000);

    auto direct = stretchNote (0.0, 1.0);
    direct.stretch = false;
    const auto a = play (fixture, SourceKind::Flex, direct, 30000, 512);
    const auto b = play (fixture, SourceKind::Flex, stretchNote (0.0, 1.0), 30000, 512);

    double maxDiff = 0.0;
    for (std::size_t i = 0; i < a.left.size(); ++i)
        maxDiff = std::max (maxDiff, static_cast<double> (std::abs (a.left[i] - b.left[i])));

    CHECK (maxDiff < 1e-5);
    CHECK (b.noteLength == a.noteLength);
    CHECK (soundingLength (b.left) == soundingLength (a.left));
}

TEST_CASE ("Time stretch rate changes duration but not pitch", "[core][stretch][voice]")
{
    test::VoiceSampleFixture fixture ("stretch_rate", makeSine(), 48000);

    const auto slow = play (fixture, SourceKind::Flex, stretchNote (0.0, 0.5), 60000, 512);
    CHECK (std::abs (slow.noteLength - 48000) <= 2);
    CHECK (soundsUntilNearEnd (slow.left, slow.noteLength));
    CHECK (std::abs (frequency (slow.left, 5000, 45000) - 480.0) < 480.0 * 0.03);

    const auto fast = play (fixture, SourceKind::Flex, stretchNote (0.0, 2.0), 60000, 512);
    CHECK (std::abs (fast.noteLength - 12000) <= 2);
    CHECK (soundsUntilNearEnd (fast.left, fast.noteLength));
    CHECK (std::abs (frequency (fast.left, 1000, 11000) - 480.0) < 480.0 * 0.03);

    // Sans stretch, Rate est une vitesse de bande : la hauteur suit.
    auto tape = stretchNote (0.0, 0.5);
    tape.stretch = false;
    const auto tapeOut = play (fixture, SourceKind::Flex, tape, 60000, 512);
    CHECK (std::abs (frequency (tapeOut.left, 5000, 45000) - 240.0) < 240.0 * 0.03);
}

TEST_CASE ("Time stretch pitch changes pitch but not duration", "[core][stretch][voice]")
{
    test::VoiceSampleFixture fixture ("stretch_pitch", makeSine(), 48000);

    const auto up = play (fixture, SourceKind::Flex, stretchNote (12.0, 1.0), 30000, 512);
    CHECK (std::abs (up.noteLength - 24000) <= 2);
    CHECK (soundsUntilNearEnd (up.left, up.noteLength));
    CHECK (std::abs (frequency (up.left, 2000, 22000) - 960.0) < 960.0 * 0.03);

    const auto down = play (fixture, SourceKind::Flex, stretchNote (-12.0, 1.0), 30000, 512);
    CHECK (std::abs (down.noteLength - 24000) <= 2);
    CHECK (soundsUntilNearEnd (down.left, down.noteLength));
    CHECK (std::abs (frequency (down.left, 2000, 22000) - 240.0) < 240.0 * 0.03);
}

TEST_CASE ("Time stretch is independent of block size and source kind", "[core][stretch][voice]")
{
    test::VoiceSampleFixture fixture ("stretch_blocks", makeSine(), 44100);

    for (const auto& note : { stretchNote (7.0, 0.75), stretchNote (-5.0, 1.6) })
    {
        auto looped = note;
        looped.loop = true;
        looped.start = 0.25;
        looped.length = 0.3;

        for (const auto& n : { note, looped })
        {
            const auto reference = play (fixture, SourceKind::Flex, n, 40000, 512);

            for (const int block : { 1, 37, 4096 })
                CHECK (play (fixture, SourceKind::Flex, n, 40000, block).left == reference.left);

            CHECK (play (fixture, SourceKind::Static, n, 40000, 333).left == reference.left);
            CHECK (fixture.underruns() == 0);
        }
    }
}

TEST_CASE ("Time stretch renders without allocating", "[core][stretch][voice][realtime]")
{
    test::VoiceSampleFixture fixture ("stretch_alloc", makeSine(), 48000);
    std::vector<float> left (512), right (512);

    for (const auto kind : { SourceKind::Flex, SourceKind::Static })
    {
        SampleVoice voice;
        voice.prepare (kHostRate, &fixture.manager.stream (0));

        std::size_t allocations = 0;
        {
            test::ScopedAllocationCounter counter;
            REQUIRE (voice.start (*fixture.slots, kind, 0, stretchNote (5.0, 0.7)));

            for (int b = 0; b < 40; ++b)
            {
                voice.render (*fixture.slots, left.data(), right.data(), 512);

                if (b == 20)
                    voice.applyLive ({ -3.0, 0.5f, 0.2f });
            }

            allocations = counter.allocations();
        }

        fixture.service();
        CHECK (allocations == 0);
    }
}

TEST_CASE ("Stretched notes follow the project tempo with the sample bpm", "[core][stretch][render]")
{
    test::VoiceSampleFixture fixture ("stretch_tempo", makeSine(), 48000);

    const auto render = [&] (float sampleBpm)
    {
        model::Project project;
        auto& sound = project.editPart (0, project.pattern (0, 0).partIndex).track (0);
        sound.sampleSlot = 0;
        sound.setParam (model::ParamId::Stretch, 1.0f);
        sound.setParam (model::ParamId::Gate, 64.0f);
        project.editPattern (0, 0).step (0, 0).trig = model::TrigType::Sample;
        project.setFlexSample (0, "sine.wav");
        project.setSampleSetup (model::MachineType::Flex, 0, { 0, sampleBpm });

        const auto out = test::renderSamplerProject (project, fixture, { 512 }, 1.0);
        return std::vector<float> (out.channel (0), out.channel (0) + out.numFrames());
    };

    // Sample à 60 BPM joué à 120 BPM : deux fois plus court, même hauteur.
    const auto doubled = render (60.0f);
    CHECK (soundsUntilNearEnd (doubled, 12000));
    CHECK (std::abs (frequency (doubled, 1000, 11000) - 480.0) < 480.0 * 0.03);

    // Sans BPM d'origine : durée du sample.
    CHECK (std::abs (soundingLength (render (0.0f)) - 24000) <= 2);
}

TEST_CASE ("Stretched render matches its stored fingerprint", "[core][stretch][reference]")
{
    // Dent de scie calculée sans fonction de la bibliothèque C : même empreinte en Debug et Release.
    render::MultiChannelBuffer saw (2, 22050);

    for (std::int64_t k = 0; k < 22050; ++k)
    {
        const double a = static_cast<double> (k) * 0.0123;
        saw.channel (0)[k] = static_cast<float> (a - std::floor (a) - 0.5);
        saw.channel (1)[k] = static_cast<float> ((a - std::floor (a)) * 0.5);
    }

    test::VoiceSampleFixture fixture ("stretch_reference", saw, 44100);
    auto note = stretchNote (5.0, 0.8);
    note.pan = 0.3f;
    note.loop = true;
    note.length = 0.6;
    const auto out = play (fixture, SourceKind::Flex, note, 40000, 512);

    render::MultiChannelBuffer buffer (2, 40000);
    std::copy (out.left.begin(), out.left.end(), buffer.channel (0));
    std::copy (out.right.begin(), out.right.end(), buffer.channel (1));

    constexpr std::uint64_t kStretchFingerprint = 0xeaed2b49614c74c6ull; // valeur fixée au module 2.3
    INFO ("empreinte 0x" << std::hex << render::fingerprint (buffer));
    CHECK (render::fingerprint (buffer) == kStretchFingerprint);
}
