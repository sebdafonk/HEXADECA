#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "VoiceTestSupport.h"

#include <decatrack/core/render/SamplerProcessor.h>
#include <decatrack/core/voice/GrainStretch.h>

using namespace decatrack;
using Catch::Matchers::WithinAbs;

namespace
{
    model::SampleSetup attributed()
    {
        model::SampleSetup s;
        s.bpm = 120.0f;
        s.gainDb = 6.0f;
        s.loopMode = model::LoopMode::PingPong;
        s.stretchMode = model::StretchMode::Beat;
        s.trimStart = 0.25f;
        s.trimEnd = 0.75f;
        s.loopPoint = 0.5f;
        s.trigQuant = 9;
        return s;
    }

    voice::NoteParams plainNote()
    {
        voice::NoteParams p;
        p.pan = -1.0f;
        p.volume = 1.0f;
        p.releaseMs = 0.0;
        return p;
    }
}


TEST_CASE ("The sample trim limits the zone a note plays", "[core][sampleeditor][voice]")
{
    test::VoiceSampleFixture fixture ("trim_zone", test::makeRamp (1, 20000), 48000);
    voice::SampleVoice voice;
    voice.prepare (48000.0, &fixture.manager.stream (0));
    auto note = plainNote();
    note.trimStart = 0.25;
    note.trimEnd = 0.5;
    REQUIRE (voice.start (*fixture.slots, voice::SourceKind::Flex, 0, note));
    CHECK (voice.zoneFirstFrame() == 5000);
    CHECK (voice.zoneFrames() == 5000);

    const auto out = test::renderVoice (fixture, voice, 6000, 512);
    CHECK_THAT (out.left[300] * 65536.0, WithinAbs (5300.0, 0.05));
    CHECK (out.left[5500] == 0.0f);
}

TEST_CASE ("Sample gain scales the note and loop points restart inside the zone", "[core][sampleeditor][voice]")
{
    test::VoiceSampleFixture fixture ("gain_loop", test::makeRamp (1, 1000), 48000);

    const auto render = [&] (voice::NoteParams note, int total)
    {
        voice::SampleVoice voice;
        voice.prepare (48000.0, &fixture.manager.stream (0));
        REQUIRE (voice.start (*fixture.slots, voice::SourceKind::Flex, 0, note));
        return test::renderVoice (fixture, voice, total, 128);
    };

    auto note = plainNote();
    const auto base = render (note, 800);
    note.sampleGain = 0.5f;
    const auto half = render (note, 800);
    CHECK_THAT (half.left[400], WithinAbs (base.left[400] * 0.5, 1e-7));

    // Boucle avant avec point de boucle à 500 : après la fin, la lecture reprend à 500.
    note = plainNote();
    note.loop = true;
    note.loopPoint = 0.5f;
    auto looped = render (note, 1400);
    CHECK_THAT (looped.left[1000] * 65536.0, WithinAbs (500.0, 0.05));
    CHECK_THAT (looped.left[1200] * 65536.0, WithinAbs (700.0, 0.05));

    // Aller-retour : de la fin vers le point de boucle, puis de nouveau vers l'avant.
    note.pingPong = true;
    const auto pingpong = render (note, 2200);
    CHECK_THAT (pingpong.left[1000] * 65536.0, WithinAbs (999.0, 0.05));
    CHECK_THAT (pingpong.left[1100] * 65536.0, WithinAbs (899.0, 0.05));
    CHECK_THAT (pingpong.left[1499] * 65536.0, WithinAbs (500.0, 0.05));
    CHECK_THAT (pingpong.left[1600] * 65536.0, WithinAbs (600.0, 0.05));
}

TEST_CASE ("Track loop and stretch follow the sample when set to AUTO", "[core][sampleeditor]")
{
    model::TrackSound sound;
    model::Step step;
    auto setup = attributed();

    sound.setParam (model::ParamId::Loop, 0.0f);
    sound.setParam (model::ParamId::Stretch, 0.0f);
    auto p = render::SamplerProcessor::noteParams (sound, step, 6000.0, setup, 120.0);
    CHECK (! p.loop);
    CHECK (! p.stretch);
    CHECK (p.trimStart == 0.25);
    CHECK_THAT (p.sampleGain, WithinAbs (1.9953, 1e-3)); // +6 dB

    sound.setParam (model::ParamId::Loop, 2.0f);
    sound.setParam (model::ParamId::Stretch, 3.0f);
    p = render::SamplerProcessor::noteParams (sound, step, 6000.0, setup, 120.0);
    CHECK (p.loop);
    CHECK (p.pingPong);
    CHECK (p.stretch);
    CHECK (p.beat);

    setup.loopMode = model::LoopMode::Off;
    setup.stretchMode = model::StretchMode::Off;
    p = render::SamplerProcessor::noteParams (sound, step, 6000.0, setup, 120.0);
    CHECK (! p.loop);
    CHECK (! p.stretch);

    sound.setParam (model::ParamId::Loop, 1.0f);
    sound.setParam (model::ParamId::Stretch, 2.0f);
    p = render::SamplerProcessor::noteParams (sound, step, 6000.0, setup, 120.0);
    CHECK (p.loop);
    CHECK (! p.pingPong);
    CHECK (p.stretch);
    CHECK (p.beat);
}

TEST_CASE ("Beat stretch uses shorter grains", "[core][sampleeditor][stretch]")
{
    voice::GrainStretch grains;
    grains.prepare (48000.0);
    const auto normal = grains.period();
    grains.setBeat (48000.0, true);
    CHECK (grains.period() < normal);
    grains.setBeat (48000.0, false);
    CHECK (grains.period() == normal);
}

TEST_CASE ("The playhead gives the position and direction of the note", "[core][sampleeditor][voice]")
{
    test::VoiceSampleFixture fixture ("playhead", test::makeRamp (1, 1000), 48000);
    voice::SampleVoice voice;
    voice.prepare (48000.0, &fixture.manager.stream (0));
    CHECK_FALSE (voice.playhead().active);

    const auto playheadAfter = [&] (voice::NoteParams note, int samples)
    {
        REQUIRE (voice.start (*fixture.slots, voice::SourceKind::Flex, 0, note));
        test::renderVoice (fixture, voice, samples, 128);
        return voice.playhead();
    };

    auto note = plainNote();
    auto head = playheadAfter (note, 250);
    CHECK (head.active);
    CHECK (head.slot == 0);
    CHECK_FALSE (head.backwards);
    CHECK_THAT (head.position, WithinAbs (0.25, 0.002));
    CHECK (voice::Playhead::unpack (head.pack()) == head);

    note.rateReverse = true;
    head = playheadAfter (note, 250);
    CHECK (head.backwards);
    CHECK_THAT (head.position, WithinAbs (0.75, 0.002));

    // Aller-retour : au retour, la tête recule ; à l'aller suivant elle avance de nouveau.
    note = plainNote();
    note.loop = true;
    note.pingPong = true;
    note.loopPoint = 0.5f;
    CHECK (playheadAfter (note, 1200).backwards);
    CHECK_FALSE (playheadAfter (note, 1700).backwards);

    // Note finie : plus de tête de lecture.
    CHECK_FALSE (playheadAfter (plainNote(), 1200).active);
}
