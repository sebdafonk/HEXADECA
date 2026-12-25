#include <catch2/catch_test_macros.hpp>

#include "SamplerTestSupport.h"
#include "VoiceTestSupport.h"
#include "ReferenceFingerprint.h"

#include <decatrack/core/render/RenderCompare.h>
#include <decatrack/core/session/ControlMapping.h>

// Module 2b : plusieurs slices jouées par une note (SliceCount, SLEN).
using namespace decatrack;
using namespace decatrack::session;
using model::ParamId;
using model::SampleSetup;

TEST_CASE ("Slice count stops at the last slice of the sample", "[core][slice][render]")
{
    model::TrackSound sound;
    model::Step step;
    const SampleSetup setup { 8, 0.0f };

    sound.setParam (ParamId::Slice, 3.0f);
    auto p = render::SamplerProcessor::noteParams (sound, step, 6000.0, setup, 120.0);
    CHECK (p.sliceSpan == 1);

    sound.setParam (ParamId::SliceCount, 3.0f);
    p = render::SamplerProcessor::noteParams (sound, step, 6000.0, setup, 120.0);
    CHECK (p.slice == 2);
    CHECK (p.sliceSpan == 3);

    step.setLock (ParamId::Slice, 7.0f);
    p = render::SamplerProcessor::noteParams (sound, step, 6000.0, setup, 120.0);
    CHECK (p.sliceSpan == 2); // slices 7 et 8

    step.setLock (ParamId::SliceCount, 64.0f);
    p = render::SamplerProcessor::noteParams (sound, step, 6000.0, setup, 120.0);
    CHECK (p.sliceSpan == 2);
}

TEST_CASE ("Several free slices play as one block", "[core][slice][render]")
{
    SampleSetup setup;
    setup.points = { { 0.0f, 0.2f }, { 0.3f, 0.7f }, { 0.4f, 0.5f }, { 0.8f, 1.0f } };
    setup.points[0].gain = 0.5f;
    setup.slices = 4;

    model::TrackSound sound;
    model::Step step;
    sound.setParam (ParamId::Slice, 1.0f);
    sound.setParam (ParamId::SliceCount, 3.0f);
    const auto p = render::SamplerProcessor::noteParams (sound, step, 6000.0, setup, 120.0);
    CHECK (p.sliceStart == 0.0f);
    CHECK (p.sliceEnd == 0.7f); // la fin la plus lointaine des trois
    CHECK (p.sliceGain == 0.5f);
}

TEST_CASE ("Voice plays several grid slices in a row", "[core][slice][voice]")
{
    constexpr std::int64_t frames = 40000;
    test::VoiceSampleFixture fixture ("slice_span", test::makeRamp (1, frames), 48000);

    for (const auto kind : { voice::SourceKind::Flex, voice::SourceKind::Static })
    {
        voice::SampleVoice v;
        v.prepare (48000.0, &fixture.manager.stream (0));

        voice::NoteParams note;
        note.pan = -1.0f;
        note.releaseMs = 0.0;
        note.sliceCount = 8;
        note.slice = 2; // trames 10000..15000
        note.sliceSpan = 3;
        REQUIRE (v.start (*fixture.slots, kind, 0, note));
        CHECK (v.zoneFirstFrame() == 10000);
        CHECK (v.zoneFrames() == 15000);

        note.slice = 7;
        REQUIRE (v.start (*fixture.slots, kind, 0, note));
        CHECK (v.zoneFrames() == 5000); // bornée à la dernière slice
        v.stop();
    }
}

TEST_CASE ("Slice count knob sits on the trig page", "[core][slice][knobs]")
{
    CHECK (pageParam (kTrigPage, 3) == ParamId::SliceCount);
    CHECK (knobToParam (ParamId::SliceCount, 0.0f) == 1.0f);
    CHECK (knobToParam (ParamId::SliceCount, 1.0f) == 64.0f);
    CHECK (formatParam (ParamId::SliceCount, 4.0f) == "4");
}

TEST_CASE ("Slice count render matches its stored fingerprint", "[core][slice][reference]")
{
    constexpr std::int64_t frames = 40000;
    test::VoiceSampleFixture fixture ("slice_span_reference", test::makeRamp (1, frames), 48000);
    model::Project project;
    project.setSampleSetup (model::MachineType::Flex, 0, { 16, 0.0f });
    auto& sound = project.editPart (0, project.pattern (0, 0).partIndex).track (0);
    sound.sampleSlot = 0;
    sound.setParam (ParamId::Slice, 3.0f);
    sound.setParam (ParamId::SliceCount, 4.0f);
    auto& pattern = project.editPattern (0, 0);
    pattern.step (0, 0).trig = model::TrigType::Sample;
    pattern.step (0, 2).trig = model::TrigType::Sample;
    pattern.step (0, 2).setLock (ParamId::Slice, 15.0f);

    const auto out = test::renderSamplerProject (project, fixture, { 512 }, 0.75);
    const auto blocks = test::renderSamplerProject (project, fixture, { 1, 37, 4096 }, 0.75);
    CHECK (render::fingerprint (out) == render::fingerprint (blocks));

    constexpr std::uint64_t kSliceSpanFingerprint = 0x60f78ed593abc677ull; // valeur fixée au module 2b
    INFO ("empreinte 0x" << std::hex << render::fingerprint (out));
    CHECK (test::referenceFingerprint (out) == kSliceSpanFingerprint);
}
