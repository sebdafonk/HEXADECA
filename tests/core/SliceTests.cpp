#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "VoiceTestSupport.h"

#include <decatrack/core/model/ProjectSerializer.h>
#include <decatrack/core/render/SamplerProcessor.h>
#include <decatrack/core/serial/ByteStream.h>
#include <decatrack/core/session/ControlMapping.h>

#include <cstring>

using namespace decatrack;
using model::ParamId;
using model::SampleSetup;
using serial::ByteWriter;
using serial::makeTag;

TEST_CASE ("Sample setup is normalised", "[core][slice][model]")
{
    CHECK (model::makeSampleSetup (1, 0.0f).slices == 0);
    CHECK (model::makeSampleSetup (2, 0.0f).slices == 2);
    CHECK (model::makeSampleSetup (500, 0.0f).slices == model::kMaxSlices);
    CHECK (model::makeSampleSetup (-3, 0.0f).slices == 0);
    CHECK (model::makeSampleSetup (0, 10.0f).bpm == model::kMinSampleBpm);
    CHECK (model::makeSampleSetup (0, 999.0f).bpm == model::kMaxSampleBpm);
    CHECK (model::makeSampleSetup (0, -5.0f).bpm == 0.0f);
    CHECK (model::makeSampleSetup (0, std::nanf ("")).bpm == 0.0f);
    CHECK (model::makeSampleSetup (0, 0.0f).isDefault());
}

TEST_CASE ("Slice parameter picks a slice and wraps", "[core][slice][model]")
{
    const auto eight = model::makeSampleSetup (8, 0.0f);
    CHECK (model::sliceIndex (eight, 0.0f) == -1);       // Slice off
    CHECK (model::sliceIndex (eight, 1.0f) == 0);
    CHECK (model::sliceIndex (eight, 8.0f) == 7);
    CHECK (model::sliceIndex (eight, 9.0f) == 0);        // reboucle
    CHECK (model::sliceIndex (eight, 64.0f) == 7);
    CHECK (model::sliceIndex (eight, 2.6f) == 2);        // arrondi
    CHECK (model::sliceIndex (SampleSetup {}, 5.0f) == -1); // sample sans slices
}

TEST_CASE ("Slices tile the sample without gaps", "[core][slice][model]")
{
    for (const int slices : { 2, 3, 7, 16, 64 })
    {
        constexpr std::int64_t frames = 11025;
        std::int64_t next = 0;

        for (int i = 0; i < slices; ++i)
        {
            const auto zone = model::sliceFrames (frames, slices, i);
            CHECK (zone.first == next);
            CHECK (zone.length > 0);
            next = zone.first + zone.length;
        }

        CHECK (next == frames);
    }

    CHECK (model::sliceFrames (1000, 4, 9).length == 1000); // index invalide : sample entier
}

TEST_CASE ("Project keeps the sample setup per slot and resets it with the file", "[core][slice][model]")
{
    model::Project project;
    project.setFlexSample (3, "kick.wav");
    project.setSampleSetup (model::MachineType::Flex, 3, { 16, 128.0f });
    project.setSampleSetup (model::MachineType::Static, 3, { 1, 90.0f }); // normalisé : 0 slice

    CHECK (project.sampleSetup (model::MachineType::Flex, 3) == SampleSetup { 16, 128.0f });
    CHECK (project.sampleSetup (model::MachineType::Static, 3) == SampleSetup { 0, 90.0f });
    CHECK (project.sampleSetup (model::MachineType::Thru, 3).isDefault());
    CHECK (project.sampleSetup (model::MachineType::Flex, -1).isDefault());

    project.setFlexSample (3, "kick.wav"); // même fichier : réglages gardés
    CHECK (project.sampleSetup (model::MachineType::Flex, 3).slices == 16);

    project.setFlexSample (3, "snare.wav");
    CHECK (project.sampleSetup (model::MachineType::Flex, 3).isDefault());
}

TEST_CASE ("Sample setup and slice parameters survive save and load", "[core][slice][format]")
{
    model::Project project;
    project.setFlexSample (0, "loop.wav");
    project.setStaticSample (5, "long.wav");
    project.setSampleSetup (model::MachineType::Flex, 0, { 32, 126.5f });
    project.setSampleSetup (model::MachineType::Static, 5, { 4, 0.0f });

    auto& sound = project.editPart (0, 0).track (2);
    sound.setParam (ParamId::Slice, 5.0f);
    sound.setParam (ParamId::Stretch, 1.0f);
    sound.setParam (ParamId::Rate, 0.5f);
    project.editPattern (0, 0).step (2, 4).setLock (ParamId::Slice, 12.0f);

    const auto loaded = model::loadProject (model::saveProject (project));
    REQUIRE (loaded.ok());
    CHECK (loaded.project == project);
}

TEST_CASE ("Older project files load without slices or stretch", "[core][slice][format]")
{
    // Fichier du module 2.2 : un sample, une part avec Pitch, sans SSET ni paramètres 11..13 ;
    // plus un SSET d'une liste inconnue, ignoré.
    std::vector<std::uint8_t> bytes;
    ByteWriter w (bytes);
    w.u32 (makeTag ('D', 'T', 'P', 'J'));
    w.u32 (1);

    const auto smpl = w.beginChunk (makeTag ('S', 'M', 'P', 'L'));
    w.u8 (0);
    w.u16 (0);
    w.string ("old.wav");
    w.endChunk (smpl);

    const auto sset = w.beginChunk (makeTag ('S', 'S', 'E', 'T'));
    w.u8 (9);
    w.u16 (0);
    w.u8 (8);
    w.f32 (120.0f);
    w.endChunk (sset);

    const auto bank = w.beginChunk (makeTag ('B', 'A', 'N', 'K'));
    w.u8 (0);
    const auto part = w.beginChunk (makeTag ('P', 'A', 'R', 'T'));
    w.u8 (0);
    const auto tsnd = w.beginChunk (makeTag ('T', 'S', 'N', 'D'));
    w.u8 (1);
    const auto parm = w.beginChunk (makeTag ('P', 'A', 'R', 'M'));
    w.u16 (0);
    w.f32 (5.0f);
    w.endChunk (parm);
    w.endChunk (tsnd);
    w.endChunk (part);
    w.endChunk (bank);

    const auto loaded = model::loadProject (bytes);
    REQUIRE (loaded.ok());

    const auto& sound = loaded.project.part (0, 0).track (1);
    CHECK (sound.param (ParamId::Pitch) == 5.0f);
    CHECK (sound.param (ParamId::Slice) == 0.0f);
    CHECK (sound.param (ParamId::Stretch) == 0.0f);
    CHECK (sound.param (ParamId::Rate) == 1.0f);
    CHECK (loaded.project.flexSample (0) == "old.wav");
    CHECK (loaded.project.sampleSetup (model::MachineType::Flex, 0).isDefault());
}

TEST_CASE ("Setup page knobs map slices, bpm, stretch and rate", "[core][slice][knobs]")
{
    using namespace session;

    CHECK (pageParam (kSrcPage, 5) == ParamId::Slice);
    CHECK (pageParam (kSrcSetupPage, 0) == ParamId::Stretch);
    CHECK (pageParam (kSrcSetupPage, 1) == ParamId::RateMode);
    CHECK (pageParam (kSrcPage, 3) == ParamId::Rate);
    CHECK_FALSE (pageParam (kSrcSetupPage, 2).has_value());
    CHECK (pageSetupKnob (kSrcSetupPage, 2) == SetupKnob::Slices);
    CHECK (pageSetupKnob (kSrcSetupPage, 3) == SetupKnob::Bpm);
    CHECK (pageSetupKnob (kSrcPage, 2) == SetupKnob::None);
    CHECK (std::strcmp (pageParamName (kSrcSetupPage, 2), "SLCS") == 0);
    CHECK (std::strcmp (pageParamName (kSrcSetupPage, 3), "BPM") == 0);
    CHECK (std::strcmp (pageParamName (kSrcSetupPage, 4), "MACH") == 0); // module 2.10
    CHECK (std::strcmp (pageParamName (kSrcSetupPage, 5), "TRES") == 0); // slices sur transitoires

    CHECK (knobToSetup (SetupKnob::Slices, 0.0f, {}).slices == 0);
    CHECK (knobToSetup (SetupKnob::Slices, 0.01f, {}).slices == 0); // 1 slice : off
    CHECK (knobToSetup (SetupKnob::Slices, 0.25f, {}).slices == 16);
    CHECK (knobToSetup (SetupKnob::Slices, 1.0f, {}).slices == model::kMaxSlices);
    CHECK (knobToSetup (SetupKnob::Bpm, 0.0f, { 8, 120.0f }) == SampleSetup { 8, 0.0f });
    CHECK (knobToSetup (SetupKnob::Bpm, 1.0f, {}).bpm == model::kMaxSampleBpm);
    CHECK (setupToKnob (SetupKnob::Slices, { 16, 0.0f }) == Catch::Approx (0.25f));
    CHECK (knobToSetup (SetupKnob::Bpm, setupToKnob (SetupKnob::Bpm, { 0, 126.5f }), {}).bpm == Catch::Approx (126.5f));
    CHECK (formatSetup (SetupKnob::Slices, {}) == "OFF");
    CHECK (formatSetup (SetupKnob::Bpm, { 0, 126.5f }) == "126.5");

    CHECK (knobToParam (ParamId::Rate, 0.5f) == 0.0f);   // -1..+1 au dixième
    CHECK (knobToParam (ParamId::Rate, 1.0f) == 1.0f);
    CHECK (knobToParam (ParamId::Rate, 0.0f) == -1.0f);
    CHECK (knobToParam (ParamId::Rate, 0.95f) == 0.9f);
    CHECK (knobToParam (ParamId::RateMode, 0.9f) == 1.0f);
    CHECK (knobToParam (ParamId::Slice, 0.1f) == 6.0f);
    CHECK (formatParam (ParamId::Slice, 0.0f) == "OFF");
    CHECK (formatParam (ParamId::Rate, 0.5f) == "0.5");
    CHECK (formatParam (ParamId::Rate, -0.9f) == "-0.9");
    CHECK (formatParam (ParamId::Rate, 0.0f) == "0.0");
    CHECK (formatParam (ParamId::RateMode, 0.0f) == "PTCH");
    CHECK (formatParam (ParamId::RateMode, 1.0f) == "TIME");
    CHECK (formatParam (ParamId::Stretch, 1.0f) == "ON");
}

TEST_CASE ("Note params resolve slice, stretch and tempo rate", "[core][slice][render]")
{
    model::TrackSound sound;
    model::Step step;
    const SampleSetup setup { 8, 60.0f };

    auto p = render::SamplerProcessor::noteParams (sound, step, 6000.0, setup, 120.0);
    CHECK (p.slice == -1); // Slice off
    CHECK_FALSE (p.stretch);
    CHECK (p.rate == 1.0);  // sans stretch, le BPM du sample ne compte pas

    sound.setParam (ParamId::Slice, 3.0f);
    sound.setParam (ParamId::Stretch, 1.0f);
    sound.setParam (ParamId::Rate, 0.5f);
    step.setLock (ParamId::Slice, 10.0f);

    p = render::SamplerProcessor::noteParams (sound, step, 6000.0, setup, 120.0);
    CHECK (p.sliceCount == 8);
    CHECK (p.slice == 1);   // p-lock 10 sur 8 slices
    CHECK (p.stretch);
    CHECK (p.rate == 2.0);  // RateMode PTCH : la durée reste calée sur le tempo (120 / 60)
    CHECK (p.pitchRate == 0.5);
    CHECK (p.rateIsPitch);

    sound.setParam (ParamId::RateMode, 1.0f); // TIME : la durée seule
    p = render::SamplerProcessor::noteParams (sound, step, 6000.0, setup, 120.0);
    CHECK (p.rate == 1.0);  // 0.5 x 120 / 60
    CHECK (p.pitchRate == 1.0);
    CHECK_FALSE (p.rateIsPitch);

    p = render::SamplerProcessor::noteParams (sound, step, 6000.0, {}, 120.0);
    CHECK (p.slice == -1);  // sample sans slices
    CHECK (p.rate == 0.5);
}

TEST_CASE ("Rate value sets direction, silence and its role", "[core][render][rate]")
{
    model::TrackSound sound;
    model::Step step;

    // Sans stretch, mode PTCH : vitesse et hauteur.
    sound.setParam (ParamId::Rate, 0.5f);
    auto p = render::SamplerProcessor::noteParams (sound, step, 6000.0, {}, 120.0);
    CHECK_FALSE (p.stretch);
    CHECK (p.rate == 0.5);
    CHECK_FALSE (p.rateReverse);

    // Négatif : à l'envers.
    sound.setParam (ParamId::Rate, -0.5f);
    p = render::SamplerProcessor::noteParams (sound, step, 6000.0, {}, 120.0);
    CHECK (p.rate == 0.5);
    CHECK (p.rateReverse);

    // 0 : la note ne part pas.
    sound.setParam (ParamId::Rate, 0.0f);
    p = render::SamplerProcessor::noteParams (sound, step, 6000.0, {}, 120.0);
    CHECK (p.rate == 0.0);

    // TIME sans TSTR : time-stretch à la vitesse demandée, hauteur inchangée ; à 1 : lecture directe.
    sound.setParam (ParamId::RateMode, 1.0f);
    sound.setParam (ParamId::Rate, 0.5f);
    p = render::SamplerProcessor::noteParams (sound, step, 6000.0, {}, 120.0);
    CHECK (p.stretch);
    CHECK (p.rate == 0.5);
    CHECK (p.pitchRate == 1.0);
    sound.setParam (ParamId::Rate, 1.0f);
    p = render::SamplerProcessor::noteParams (sound, step, 6000.0, {}, 120.0);
    CHECK_FALSE (p.stretch);

    // Verrou sur un pas.
    step.setLock (ParamId::Rate, -0.3f);
    p = render::SamplerProcessor::noteParams (sound, step, 6000.0, {}, 120.0);
    CHECK (p.rateReverse);
    CHECK (p.rate == Catch::Approx (0.3));
}

TEST_CASE ("Voice plays a slice with start and length inside it", "[core][slice][voice]")
{
    constexpr std::int64_t frames = 40000;
    test::VoiceSampleFixture fixture ("slice_zone", test::makeRamp (1, frames), 48000);

    for (const auto kind : { voice::SourceKind::Flex, voice::SourceKind::Static })
    {
        voice::SampleVoice v;
        v.prepare (48000.0, &fixture.manager.stream (0));

        voice::NoteParams note;
        note.pan = -1.0f;
        note.releaseMs = 0.0;
        note.sliceCount = 8;
        note.slice = 5;       // trames 25000..30000
        note.start = 0.2;     // + 1000
        note.length = 0.5;    // 2500 trames
        REQUIRE (v.start (*fixture.slots, kind, 0, note));
        CHECK (v.zoneFirstFrame() == 26000);
        CHECK (v.zoneFrames() == 2500);

        const auto out = test::renderVoice (fixture, v, 3000, 256);
        CHECK (out.left[0] == static_cast<float> (26000.0 / 65536.0));
        CHECK (out.left[1000] == static_cast<float> (27000.0 / 65536.0));
        CHECK (out.left[2600] == 0.0f); // fin de la zone
        CHECK_FALSE (v.isActive());

        // Longueur au-delà de la slice : bornée à la fin de la slice.
        note.length = 1.0;
        note.start = 0.9;
        REQUIRE (v.start (*fixture.slots, kind, 0, note));
        CHECK (v.zoneFirstFrame() == 29500);
        CHECK (v.zoneFrames() == 500);
        v.stop();
    }
}

TEST_CASE ("Voice rate 0 is silent, negative rate plays backwards", "[core][voice][rate]")
{
    constexpr std::int64_t frames = 40000;
    test::VoiceSampleFixture fixture ("rate_reverse", test::makeRamp (1, frames), 48000);

    voice::SampleVoice v;
    v.prepare (48000.0, &fixture.manager.stream (0));

    voice::NoteParams note;
    note.pan = -1.0f;
    note.releaseMs = 0.0;

    note.rate = 0.0; // RATE 0 : la note ne part pas
    CHECK_FALSE (v.start (*fixture.slots, voice::SourceKind::Flex, 0, note));
    CHECK_FALSE (v.isActive());

    note.rate = 1.0;
    note.rateReverse = true;
    note.length = 0.25; // 10000 trames
    REQUIRE (v.start (*fixture.slots, voice::SourceKind::Flex, 0, note));
    const auto out = test::renderVoice (fixture, v, 4000, 256);
    CHECK (out.left[1000] == static_cast<float> (8999.0 / 65536.0)); // zone 0..9999 lue à l'envers
    CHECK (out.left[1000] < out.left[500]);

    // Time-stretch : la durée suit rate, la hauteur pitchRate.
    voice::NoteParams stretched;
    stretched.stretch = true;
    stretched.rate = 2.0;
    stretched.pitchRate = 0.5;
    REQUIRE (v.start (*fixture.slots, voice::SourceKind::Flex, 0, stretched));
    CHECK (v.increment() == 2.0);
    CHECK (v.pitchIncrement() == 0.5);
}
