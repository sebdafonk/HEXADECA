#include <catch2/catch_test_macros.hpp>

#include "AllocationTracker.h"
#include "SamplerTestSupport.h"
#include "SequencerTestSupport.h"
#include "VoiceTestSupport.h"

#include <decatrack/core/render/RenderCompare.h>
#include <decatrack/core/session/LockEditing.h>

#include <memory>
#include <vector>

using namespace decatrack;
using model::ParamId;

namespace
{
    constexpr int kStep = 6000; // 48 kHz, 120 BPM

    // T1 sur le slot Flex 0 : trig Sample au pas 0 (Gate 16 pas : la note tient), trig Lock au pas 2
    // (Volume 0.25), trig Lock au pas 4 (Pan à droite), trig Sample sans lock au pas 6.
    // T2 sur le même slot : un trig Lock seul au pas 1 (aucune note à modifier).
    model::Project makeLockProject()
    {
        model::Project project;
        auto& part = project.editPart (0, project.pattern (0, 0).partIndex);

        for (const int t : { 0, 1 })
        {
            part.track (t).machine = model::MachineType::Flex;
            part.track (t).sampleSlot = 0;
        }

        part.track (0).setParam (ParamId::Gate, 16.0f);

        auto& pattern = project.editPattern (0, 0);
        pattern.step (0, 0).trig = model::TrigType::Sample;
        pattern.step (0, 2).trig = model::TrigType::Lock;
        pattern.step (0, 2).setLock (ParamId::Volume, 0.25f);
        pattern.step (0, 4).trig = model::TrigType::Lock;
        pattern.step (0, 4).setLock (ParamId::Pan, 1.0f);
        pattern.step (0, 6).trig = model::TrigType::Sample;
        pattern.step (1, 1).trig = model::TrigType::Lock;
        pattern.step (1, 1).setLock (ParamId::Volume, 1.0f);
        return project;
    }

    int leftOf (int track) { return trackOutputBus (track) * kChannelsPerBus; }
    int rightOf (int track) { return leftOf (track) + 1; }
}

TEST_CASE ("Lock editing turns empty steps into lock trigs and back", "[core][session][plock]")
{
    model::Project project;
    const session::PatternRef ref;
    // Relu à chaque fois : le projet copie le pattern à la première écriture (CopyOnWrite).
    const auto step = [&] { return project.pattern (0, 0).step (2, 5); };

    CHECK (session::stepParamValue (project, ref, 2, 5, ParamId::Volume) == model::paramInfo (ParamId::Volume).defaultValue);

    REQUIRE (session::setStepLock (project, ref, 2, 5, ParamId::Volume, 0.3f));
    CHECK (step().trig == model::TrigType::Lock);
    CHECK (session::isLocked (project, ref, 2, 5, ParamId::Volume));
    CHECK (session::stepParamValue (project, ref, 2, 5, ParamId::Volume) == 0.3f);

    REQUIRE (session::setStepLock (project, ref, 2, 5, ParamId::Pitch, 99.0f)); // borné
    CHECK (session::stepParamValue (project, ref, 2, 5, ParamId::Pitch) == model::paramInfo (ParamId::Pitch).maxValue);

    CHECK (session::clearStepLock (project, ref, 2, 5, ParamId::Volume));
    CHECK_FALSE (session::clearStepLock (project, ref, 2, 5, ParamId::Volume));
    CHECK (step().trig == model::TrigType::Lock); // il reste le lock de Pitch

    CHECK (session::clearStepLock (project, ref, 2, 5, ParamId::Pitch));
    CHECK (step().isDefault()); // trig Lock vide : pas vide

    SECTION ("a sample trig keeps its trig without locks")
    {
        project.editPattern (0, 0).step (2, 5).trig = model::TrigType::Sample;
        REQUIRE (session::setStepLock (project, ref, 2, 5, ParamId::Pan, -0.5f));
        CHECK (step().trig == model::TrigType::Sample);
        CHECK (session::hasLocks (project, ref, 2, 5));
        CHECK (session::clearStepLocks (project, ref, 2, 5));
        CHECK (step().trig == model::TrigType::Sample);
        CHECK_FALSE (session::hasLocks (project, ref, 2, 5));
    }

    SECTION ("invalid targets are ignored")
    {
        CHECK_FALSE (session::setStepLock (project, ref, -1, 0, ParamId::Pitch, 1.0f));
        CHECK_FALSE (session::setStepLock (project, ref, kNumTracks, 0, ParamId::Pitch, 1.0f));
        CHECK_FALSE (session::setStepLock (project, ref, 0, model::kMaxSteps, ParamId::Pitch, 1.0f));
        CHECK_FALSE (session::setStepLock (project, ref, 0, 0, ParamId::Count, 1.0f));
        CHECK_FALSE (session::clearStepLocks (project, ref, 0, 0));
    }
}

TEST_CASE ("Sequencer emits lock trigs without MIDI notes", "[core][seq][plock]")
{
    auto project = makeLockProject();
    project.editPattern (0, 0).setSwing (75);

    test::SeqRun run;
    run.totalSamples = 8 * kStep + 4000;
    const auto rec = test::runSequencer (project, run);

    // Trigs Lock : T2 pas 1 (impair, retardé d'un demi-pas par le swing), T1 pas 2 et 4.
    REQUIRE (rec.lockTrigs.size() == 3);
    CHECK (rec.lockTrigs[0].track == 1);
    CHECK (rec.lockTrigs[0].sample == kStep + kStep / 2);
    CHECK (rec.lockTrigs[0].step == 1);
    CHECK (rec.lockTrigs[1].sample == 2 * kStep);
    CHECK (rec.lockTrigs[2].sample == 4 * kStep);

    // Notes MIDI : seulement les trigs Sample de T1 (pas 0 et 6) ; la note du pas 0 n'est
    // coupée qu'au trig Sample du pas 6, pas par les trigs Lock.
    CHECK (rec.trigSamples (0) == std::vector<std::int64_t> { 0, 6 * kStep });
    CHECK (rec.trigs (1).empty());

    std::vector<std::int64_t> noteOffs;
    for (const auto& e : rec.events)
        if (! e.noteOn)
            noteOffs.push_back (e.sample);

    CHECK (noteOffs == std::vector<std::int64_t> { 6 * kStep });
}

TEST_CASE ("Lock trig parameters replace only the locked values", "[core][voice][plock]")
{
    const voice::LiveParams current { 3.0, 0.5f, -0.2f };

    model::Step step;
    step.trig = model::TrigType::Lock;
    step.setLock (ParamId::Gate, 4.0f);
    step.setLock (ParamId::Start, 0.5f);
    CHECK_FALSE (render::SamplerProcessor::lockTrigParams (current, step).has_value());

    step.setLock (ParamId::Volume, 0.1f);
    const auto live = render::SamplerProcessor::lockTrigParams (current, step);
    REQUIRE (live.has_value());
    CHECK (live->pitch == 3.0);
    CHECK (live->volume == 0.1f);
    CHECK (live->pan == -0.2f);
}

TEST_CASE ("Voice applies live pitch at once and ramps volume", "[core][voice][plock]")
{
    test::VoiceSampleFixture fixture ("plock_voice", test::makeConstant (1, 48000, 0.5f), 48000);
    voice::SampleVoice v;
    v.prepare (48000.0, nullptr);

    v.applyLive ({ 12.0, 1.0f, 0.0f }); // voix arrêtée : rien
    CHECK_FALSE (v.isActive());

    voice::NoteParams params;
    params.volume = 1.0f;
    REQUIRE (v.start (*fixture.slots, voice::SourceKind::Flex, 0, params));
    CHECK (v.increment() == 1.0);

    v.applyLive ({ 12.0, 0.5f, 0.0f });
    CHECK (v.increment() == 2.0);
    CHECK (v.liveParams().volume == 0.5f);

    const int declick = 96; // 2 ms à 48 kHz
    const auto out = test::renderVoice (fixture, v, declick + 10, 32);
    const float centre = voice::constantPowerPan (0.0f).left;

    CHECK (out.left[0] == 0.5f * 1.0f * centre);                   // le premier échantillon garde l'ancien gain
    CHECK (out.left[declick / 2] < out.left[1]);                    // rampe descendante
    CHECK (out.left[declick / 2] > 0.5f * 0.5f * centre);
    CHECK (out.left[declick] == 0.5f * 0.5f * centre);              // valeur exacte au bout de la rampe
    CHECK (out.left[declick + 9] == 0.5f * 0.5f * centre);
}

TEST_CASE ("Lock trigs change the playing note without retriggering it", "[core][voice][render][plock]")
{
    test::VoiceSampleFixture fixture ("plock_render", test::makeConstant (1, 96000, 0.5f), 48000);
    int noteOns = 0;

    const auto out = test::renderSamplerProject (makeLockProject(), fixture, { 512 }, 1.0,
                                                 [&] (const render::SamplerProcessor& sampler, std::int64_t)
                                                 {
                                                     for (const auto& e : sampler.midiOutput())
                                                         noteOns += e.isNoteOn() ? 1 : 0;
                                                 });

    const float volume = model::paramInfo (ParamId::Volume).defaultValue;
    const auto centre = voice::constantPowerPan (0.0f);
    const auto right = voice::constantPowerPan (1.0f);
    const int declick = 96;

    CHECK (out.sample (leftOf (0), 2 * kStep - 1) == 0.5f * volume * centre.left);
    CHECK (out.sample (leftOf (0), 2 * kStep) == 0.5f * volume * centre.left);
    CHECK (out.sample (leftOf (0), 2 * kStep + declick) == 0.5f * 0.25f * centre.left);
    CHECK (out.sample (leftOf (0), 4 * kStep - 1) == 0.5f * 0.25f * centre.left); // le lock tient

    CHECK (out.sample (rightOf (0), 4 * kStep + declick) == 0.5f * 0.25f * right.right);
    CHECK (out.sample (leftOf (0), 6 * kStep - 1) == 0.5f * 0.25f * right.left);

    // Nouveau trig Sample : valeurs de la part, une fois le fondu de l'ancienne note fini.
    CHECK (out.sample (leftOf (0), 6 * kStep + declick + 10) == 0.5f * volume * centre.left);
    CHECK (out.sample (rightOf (0), 6 * kStep + declick + 10) == 0.5f * volume * centre.right);

    // T2 : un trig Lock sans note ne joue rien.
    CHECK (render::channelStats (out, leftOf (1)).firstNonZero < 0);
    CHECK (noteOns == 2);
}

TEST_CASE ("Lock trig render does not depend on block size and does not allocate", "[core][voice][render][plock][realtime]")
{
    test::VoiceSampleFixture fixture ("plock_blocks", test::makeConstant (2, 96000, 0.25f), 44100, 3000);
    auto project = makeLockProject();
    project.editPattern (0, 0).step (0, 2).setLock (ParamId::Pitch, 7.0f);

    const auto regular = test::renderSamplerProject (project, fixture, { 512 }, 1.0);
    const auto irregular = test::renderSamplerProject (project, fixture, { 1, 37, 512, 100, 4096, 3 }, 1.0);
    CHECK (render::compareRenders (regular, irregular).identical);

    rt::SnapshotExchange<model::Project> projects;
    projects.publish (std::make_unique<model::Project> (project));
    render::SamplerProcessor sampler (projects, fixture.manager);
    render::OfflineRenderer renderer;
    render::RenderSettings settings;
    settings.seconds = 1.0;
    REQUIRE (renderer.prepare (settings, sampler));

    std::size_t allocations = 0;
    bool more = true;

    while (more)
    {
        fixture.service();
        test::ScopedAllocationCounter counter;
        more = renderer.processNextBlock();
        allocations += counter.allocations();
    }

    CHECK (allocations == 0);
    CHECK (sampler.getSequencer().lockTrigsFired() > 0);
}
