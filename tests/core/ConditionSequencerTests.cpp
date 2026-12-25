#include <catch2/catch_test_macros.hpp>

#include "SequencerTestSupport.h"

#include <decatrack/core/seq/ConditionState.h>

using namespace decatrack;
using namespace decatrack::test;
using model::ConditionType;

namespace
{
    model::TrigCondition cond (ConditionType type, int a = 0, int b = 0)
    {
        return model::makeCondition (static_cast<int> (type), a, b);
    }

    // Pattern de 4 pas (un tour = 4 x 6000 échantillons), 12 tours.
    constexpr std::int64_t kLoop = 4 * kStep;

    SeqRun twelveLoops()
    {
        SeqRun run;
        run.totalSamples = 12 * kLoop;
        return run;
    }

    model::Project fourStepProject()
    {
        model::Project project;
        project.editPattern (0, 0).setLength (4);
        return project;
    }
}

TEST_CASE ("Ratio conditions play on their loop of the track", "[core][seq][cond]")
{
    auto project = fourStepProject();
    auto& pattern = project.editPattern (0, 0);
    addTrigs (pattern, 0, { 0 });
    pattern.step (0, 0).condition = cond (ConditionType::Ratio, 1, 2);
    addTrigs (pattern, 1, { 1 });
    pattern.step (1, 1).condition = cond (ConditionType::Ratio, 2, 3);

    // Polymétrie : T3 tourne sur 3 pas ; 3:4 joue son 4e tour sur 4.
    pattern.setTrackLength (2, 3);
    addTrigs (pattern, 2, { 2 });
    pattern.step (2, 2).condition = cond (ConditionType::Ratio, 3, 4);

    const auto rec = runSequencer (project, twelveLoops());

    CHECK (rec.trigSamples (0) == multiples (2 * kLoop, 6));
    CHECK (rec.trigSamples (1) == multiples (3 * kLoop, 4, kLoop + kStep));
    // Tours de 3 pas : le tour n de T3 commence à 3 n pas ; pas 2 des tours 2, 6, 10...
    CHECK (rec.trigSamples (2) == multiples (4 * 3 * kStep, 4, (2 * 3 + 2) * kStep));
}

TEST_CASE ("Fill conditions follow the fill mode", "[core][seq][cond]")
{
    auto project = fourStepProject();
    auto& pattern = project.editPattern (0, 0);
    addTrigs (pattern, 0, { 0 });
    pattern.step (0, 0).condition = cond (ConditionType::Fill);
    addTrigs (pattern, 1, { 0 });
    pattern.step (1, 0).condition = cond (ConditionType::NotFill);

    auto run = twelveLoops();
    const auto normal = runSequencer (project, run);
    run.fill = true;
    const auto fill = runSequencer (project, run);

    CHECK (normal.trigSamples (0).empty());
    CHECK (normal.trigSamples (1).size() == 12);
    CHECK (fill.trigSamples (0).size() == 12);
    CHECK (fill.trigSamples (1).empty());
}

TEST_CASE ("PRE and NEI conditions follow earlier results", "[core][seq][cond]")
{
    auto project = fourStepProject();
    auto& pattern = project.editPattern (0, 0);

    // T1 : 1:2 au pas 0, PRE au pas 2, !PRE au pas 3. T2 : NEI au pas 1 (regarde T1).
    addTrigs (pattern, 0, { 0, 2, 3 });
    pattern.step (0, 0).condition = cond (ConditionType::Ratio, 1, 2);
    pattern.step (0, 2).condition = cond (ConditionType::Pre);
    pattern.step (0, 3).condition = cond (ConditionType::NotPre);
    addTrigs (pattern, 1, { 1 });
    pattern.step (1, 1).condition = cond (ConditionType::Neighbor);

    const auto rec = runSequencer (project, twelveLoops());
    const auto t1 = rec.trigSamples (0);
    const auto t2 = rec.trigSamples (1);

    for (int loop = 0; loop < 12; ++loop)
    {
        const auto at = [&] (int step) { return loop * kLoop + step * kStep; };
        const auto has = [] (const std::vector<std::int64_t>& v, std::int64_t s) { return std::find (v.begin(), v.end(), s) != v.end(); };
        const bool even = loop % 2 == 0;

        CHECK (has (t1, at (0)) == even);
        CHECK (has (t1, at (2)) == even);
        CHECK (has (t1, at (3)) == ! even);
        CHECK (has (t2, at (1)) == even);
    }
}

TEST_CASE ("First condition plays only the first loop after start or a jump", "[core][seq][cond]")
{
    auto project = fourStepProject();
    auto& pattern = project.editPattern (0, 0);
    addTrigs (pattern, 0, { 1 });
    pattern.step (0, 1).condition = cond (ConditionType::First);
    addTrigs (pattern, 1, { 1 });
    pattern.step (1, 1).condition = cond (ConditionType::NotFirst);

    const auto rec = runSequencer (project, twelveLoops());
    CHECK (rec.trigSamples (0) == std::vector<std::int64_t> { kStep });
    CHECK (rec.trigSamples (1) == multiples (kLoop, 11, kLoop + kStep));

    // Hôte : un saut relance le premier tour.
    Transport transport;
    transport.prepare (48000.0);
    seq::Sequencer sequencer;
    SeqRecorder recorder;
    const auto play = [&] (double ppq, int blocks)
    {
        for (int b = 0; b < blocks; ++b)
        {
            HostPosition host;
            host.isPlaying = true;
            host.hasPpq = true;
            host.ppqPosition = ppq + b * 1000.0 / kQuarter;
            transport.beginBlock (&host, 1000);
            sequencer.process (transport, project, recorder);
            recorder.blockStart += 1000;
        }
    };

    play (8.0, 72);  // part du tour 8 (ppq 8 = 32 pas), 3 tours
    play (40.0, 24); // saut au tour 40
    CHECK (recorder.trigs (0).size() == 2);
    CHECK (recorder.trigs (0)[0].tick == 33);
    CHECK (recorder.trigs (0)[1].tick == 161);
}

TEST_CASE ("Conditions gate lock trigs too and count skipped trigs", "[core][seq][cond][plock]")
{
    auto project = fourStepProject();
    auto& pattern = project.editPattern (0, 0);
    pattern.step (0, 2).trig = model::TrigType::Lock;
    pattern.step (0, 2).setLock (model::ParamId::Volume, 0.5f);
    pattern.step (0, 2).condition = cond (ConditionType::Ratio, 2, 2);

    const auto rec = runSequencer (project, twelveLoops());
    REQUIRE (rec.lockTrigs.size() == 6);
    CHECK (rec.lockTrigs[0].sample == kLoop + 2 * kStep);
    CHECK (rec.lockTrigs[1].sample == 3 * kLoop + 2 * kStep);
    CHECK (rec.events.empty());
}

TEST_CASE ("Probability conditions give the same trigs on every render", "[core][seq][cond]")
{
    auto project = fourStepProject();
    auto& pattern = project.editPattern (0, 0);
    addAllSteps (pattern, 0);
    addAllSteps (pattern, 1);

    for (int s = 0; s < 4; ++s)
    {
        pattern.step (0, s).condition = cond (ConditionType::Probability, 50);
        pattern.step (1, s).condition = cond (ConditionType::Probability, 50);
    }

    auto run = twelveLoops();
    run.totalSamples *= 4; // 192 pas par piste
    const auto a = runSequencer (project, run);
    run.blockSizes = { 64, 3000, 7 };
    const auto b = runSequencer (project, run);

    CHECK (a.events == b.events);
    CHECK (a.trigs (0).size() > 60);
    CHECK (a.trigs (0).size() < 132);
    CHECK (a.trigSamples (0) != a.trigSamples (1)); // tirages propres à chaque piste
}
