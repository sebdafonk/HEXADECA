#include <catch2/catch_test_macros.hpp>

#include "SequencerTestSupport.h"

#include <decatrack/core/midi/PatternExport.h>
#include <decatrack/core/model/ProjectSerializer.h>
#include <decatrack/core/session/PatternEditing.h>
#include <decatrack/core/session/TrigEditing.h>

// Module 2d : trigless trig (relance les LFO et l'enveloppe du filtre, sans le sample) et one-shot.
using namespace decatrack;
using model::ParamId;
using model::TrigType;

namespace
{
    constexpr std::int64_t kStep = 6000;           // 120 BPM, 48 kHz
    constexpr std::int64_t kLoop = 16 * kStep;     // un pattern de 16 pas

    model::Step& stepOf (model::Project& project, int track, int step) { return project.editPattern (0, 0).step (track, step); }

    model::Project oneShotProject()
    {
        model::Project project;

        for (const int s : { 2, 6 })
        {
            stepOf (project, 0, s).trig = TrigType::Sample;
            stepOf (project, 0, s).oneShot = true;
        }

        stepOf (project, 0, 8).trig = TrigType::Sample;  // ordinaire, meme piste
        stepOf (project, 1, 4).trig = TrigType::Sample;  // one-shot d'une autre piste
        stepOf (project, 1, 4).oneShot = true;
        return project;
    }

    // Un sequenceur en horloge interne, avance bloc par bloc.
    struct Runner
    {
        explicit Runner (const model::Project& p) : project (p)
        {
            transport.prepare (48000.0);
            transport.setInternalTempo (120.0);
            transport.setInternalPlaying (true);
        }

        void run (std::int64_t samples)
        {
            for (std::int64_t done = 0; done < samples; done += 500)
            {
                transport.beginBlock (nullptr, 500);
                sequencer.process (transport, project, recorder);
                recorder.blockStart += 500;
            }
        }

        model::Project project;
        Transport transport;
        seq::Sequencer sequencer;
        test::SeqRecorder recorder;
    };
}

TEST_CASE ("Trigless trig emits a lock event and no note", "[core][trigless][seq]")
{
    model::Project project;
    stepOf (project, 0, 0).trig = TrigType::Sample;
    stepOf (project, 0, 4).trig = TrigType::Trigless;
    stepOf (project, 0, 6).trig = TrigType::Trigless;
    stepOf (project, 0, 6).condition = { model::ConditionType::First };

    Runner runner (project);
    runner.run (2 * kLoop);

    CHECK (runner.sequencer.trigsFired() == 2);
    CHECK (runner.sequencer.lockTrigsFired() == 3); // pas 5 deux fois, pas 7 au premier passage
    REQUIRE (runner.recorder.lockTrigs.size() == 3);
    CHECK (runner.recorder.lockTrigs[0].sample == 4 * kStep);

    for (const auto& event : runner.recorder.trigs (0))
        CHECK (event.step == 0);
}

TEST_CASE ("One-shot trigs of a track play once until re-armed", "[core][oneshot][seq]")
{
    Runner runner (oneShotProject());
    runner.run (2 * kLoop);

    // T1 : le premier one-shot (pas 3) desarme aussi celui du pas 7 ; le trig ordinaire joue toujours.
    CHECK (runner.recorder.trigSamples (0) == std::vector<std::int64_t> { 2 * kStep, 8 * kStep, kLoop + 8 * kStep });
    CHECK (runner.recorder.trigSamples (1) == std::vector<std::int64_t> { 4 * kStep });
    CHECK (runner.sequencer.spentOneShots() == 0b11u);
    CHECK (runner.sequencer.spentRecordOneShots() == 0u);

    runner.sequencer.armOneShots (1u);
    runner.run (kLoop);
    CHECK (runner.recorder.trigSamples (0).size() == 5);
    CHECK (runner.recorder.trigSamples (1).size() == 1);

    runner.sequencer.disarmOneShots (1u);
    runner.run (kLoop);
    CHECK (runner.recorder.trigSamples (0).size() == 6); // seul le trig ordinaire

    runner.sequencer.reset();
    CHECK (runner.sequencer.spentOneShots() == 0u);
}

TEST_CASE ("Stop and restart do not re-arm one-shots", "[core][oneshot][seq]")
{
    Runner runner (oneShotProject());
    runner.run (kLoop);
    runner.transport.setInternalPlaying (false);
    runner.run (kStep);
    runner.transport.setInternalPlaying (true);
    runner.run (kLoop);

    CHECK (runner.recorder.trigSamples (1).size() == 1);
}

TEST_CASE ("One-shot keeps its retrigs and is not spent by a false condition", "[core][oneshot][seq]")
{
    model::Project project;
    auto& step = stepOf (project, 0, 0);
    step.trig = TrigType::Sample;
    step.oneShot = true;
    step.condition = { model::ConditionType::Ratio, 2, 2 }; // au deuxieme passage seulement
    step.setLock (ParamId::TrigCount, 2.0f);
    step.setLock (ParamId::RetrigCount, 1.0f);
    step.setLock (ParamId::RetrigTime, 0.25f);

    Runner runner (project);
    runner.run (4 * kLoop);

    const auto samples = runner.recorder.trigSamples (0);
    REQUIRE (samples.size() == 4); // deux departs et leurs retrigs, une seule fois
    CHECK (samples[0] == kLoop);
    CHECK (samples[3] == kLoop + kStep / 2 + kStep / 4);
}

TEST_CASE ("Record one-shots are armed apart from play one-shots", "[core][oneshot][seq]")
{
    struct Records final : seq::SequencerListener
    {
        int plays = 0, records = 0;
        void onTrig (const seq::TrigEvent&) noexcept override { ++plays; }
        void onRecordTrig (const seq::TrigEvent&) noexcept override { ++records; }
    } heard;

    model::Project project;
    auto& step = stepOf (project, 2, 0);
    step.trig = TrigType::Sample;
    step.oneShot = true;
    step.record = true;
    step.recordOneShot = true;

    Transport transport;
    transport.prepare (48000.0);
    transport.setInternalPlaying (true);
    seq::Sequencer sequencer;

    const auto run = [&]
    {
        for (std::int64_t done = 0; done < 2 * kLoop; done += 500)
        {
            transport.beginBlock (nullptr, 500);
            sequencer.process (transport, project, heard);
        }
    };

    run();
    CHECK (heard.plays == 1);
    CHECK (heard.records == 1);
    CHECK (sequencer.spentRecordOneShots() == 0b100u);

    sequencer.armRecordOneShots (~0u);
    run();
    CHECK (heard.plays == 1);
    CHECK (heard.records == 2);
}

TEST_CASE ("Trigless and one-shot steps are saved, older projects unchanged", "[core][trigless][format]")
{
    model::Project project;
    stepOf (project, 0, 0).trig = TrigType::Sample;
    const auto plain = model::saveProject (project);

    const auto contains = [] (const std::vector<std::uint8_t>& bytes, const std::string& tag)
    { return std::search (bytes.begin(), bytes.end(), tag.begin(), tag.end()) != bytes.end(); };
    CHECK_FALSE (contains (plain, "ONCE"));

    stepOf (project, 0, 0).oneShot = true;
    stepOf (project, 0, 1).trig = TrigType::Trigless;
    stepOf (project, 0, 2).record = true;
    stepOf (project, 0, 2).recordOneShot = true;

    const auto loaded = model::loadProject (model::saveProject (project));
    REQUIRE (loaded.ok());
    CHECK (loaded.project.pattern (0, 0) == project.pattern (0, 0));
}

TEST_CASE ("Editing trigless and one-shot trigs", "[core][trigless][session]")
{
    model::Project project;
    const session::PatternRef ref;
    const auto step = [&] (int s) -> const model::Step& { return project.pattern (0, 0).step (0, s); };

    CHECK_FALSE (session::setStepTrigType (project, ref, 0, 0, TrigType::Trigless)); // pas vide
    CHECK_FALSE (session::setStepOneShot (project, ref, 0, 0, false, true));

    session::toggleTrig (project, ref, 0, 0);
    CHECK (session::setStepOneShot (project, ref, 0, 0, false, true));
    CHECK (step (0).isOneShot());
    CHECK_FALSE (session::setStepTrigType (project, ref, 0, 0, TrigType::Lock)); // sans p-lock
    CHECK (session::setStepTrigType (project, ref, 0, 0, TrigType::Trigless));
    CHECK_FALSE (step (0).oneShot);
    CHECK (session::setStepTrigType (project, ref, 0, 0, TrigType::Sample));

    session::toggleRecordTrig (project, ref, 0, 3);
    CHECK (session::setStepOneShot (project, ref, 0, 3, true, true));
    session::toggleTrig (project, ref, 0, 3);
    session::toggleTrig (project, ref, 0, 3); // le trig de lecture part, l'enregistrement reste
    CHECK (step (3).isRecordOneShot());
    session::toggleRecordTrig (project, ref, 0, 3);
    CHECK (step (3).isDefault());
}

TEST_CASE ("Midi export gives no note to a trigless trig", "[core][trigless][midi]")
{
    model::Project project;
    stepOf (project, 0, 0).trig = TrigType::Sample;
    stepOf (project, 0, 8).trig = TrigType::Trigless;
    stepOf (project, 0, 12).trig = TrigType::Sample;
    stepOf (project, 0, 12).oneShot = true;

    const auto sequence = midifile::exportSequence (project, {});
    REQUIRE (sequence.tracks.size() == 1);
    CHECK (sequence.tracks[0].notes.size() == 2);
}
