#include <catch2/catch_test_macros.hpp>

#include "SequencerTestSupport.h"

#include <decatrack/core/seq/Sequencer.h>

#include <algorithm>
#include <cstdint>
#include <vector>

using namespace decatrack;
using namespace decatrack::test;

TEST_CASE ("Sequencer plays trigs on the exact samples of the internal clock", "[core][seq]")
{
    model::Project project;
    addTrigs (project.editPattern (0, 0), 0, { 0, 4 });

    SeqRun run;
    run.totalSamples = 4 * 48000; // 32 pas : deux tours du pattern de 16
    const auto rec = runSequencer (project, run);

    CHECK (rec.trigSamples (0) == std::vector<std::int64_t> { 0, 4 * kStep, 16 * kStep, 20 * kStep });

    for (const auto& e : rec.trigs (0))
        CHECK (e.step == (e.tick % 16));
}

TEST_CASE ("Sequencer steps follow the host position", "[core][seq][host]")
{
    model::Project project;
    auto& pattern = project.editPattern (0, 0);
    addTrigs (pattern, 0, { 0, 4 });
    addTrigs (pattern, 1, { 14 });

    SECTION ("starting in the middle of the pattern")
    {
        SeqRun run;
        run.totalSamples = 16 * kStep;
        run.hostStartPpq = 1.0; // = pas 4
        const auto rec = runSequencer (project, run);
        const auto trigs = rec.trigs (0);

        REQUIRE (trigs.size() == 2);
        CHECK (trigs[0].sample == 0);
        CHECK (trigs[0].step == 4);
        CHECK (trigs[1].sample == 12 * kStep); // tick 16 = pas 0
        CHECK (trigs[1].step == 0);
    }

    SECTION ("negative host positions (pre-roll)")
    {
        SeqRun run;
        run.hostStartPpq = -0.5; // ticks -2 et -1 = pas 14 et 15
        const auto rec = runSequencer (project, run);

        CHECK (rec.trigSamples (1) == std::vector<std::int64_t> { 0 });
        CHECK (rec.trigs (1)[0].tick == -2);
        CHECK (rec.trigSamples (0) == std::vector<std::int64_t> { 2 * kStep, 6 * kStep });
    }

    SECTION ("a host loop jumps back to the right step")
    {
        // L'hôte boucle toutes les 47 x 512 = 24064 échantillons (un peu plus d'une noire).
        constexpr int kBlock = 512;
        constexpr std::int64_t kLoop = 47 * kBlock;

        Transport transport;
        transport.prepare (48000.0);
        seq::Sequencer sequencer;
        test::SeqRecorder rec;

        for (; rec.blockStart < 3 * kLoop; rec.blockStart += kBlock)
        {
            HostPosition host;
            host.isPlaying = true;
            host.hasPpq = true;
            host.ppqPosition = static_cast<double> (rec.blockStart % kLoop) / kQuarter;
            transport.beginBlock (&host, kBlock);
            sequencer.process (transport, project, rec);
        }

        CHECK (rec.trigSamples (0) == std::vector<std::int64_t> { 0, kQuarter, kLoop, kLoop + kQuarter,
                                                                  2 * kLoop, 2 * kLoop + kQuarter });
    }
}

TEST_CASE ("Sequencer loops each track on its own length", "[core][seq][polymeter]")
{
    model::Project project;
    auto& pattern = project.editPattern (0, 0);
    pattern.setTrackLength (0, 3);
    pattern.setTrackLength (2, 5);
    addTrigs (pattern, 0, { 0 });
    addTrigs (pattern, 1, { 0 });
    addTrigs (pattern, 2, { 4 });

    SeqRun run;
    run.totalSamples = 48 * kStep;
    const auto rec = runSequencer (project, run);

    CHECK (rec.trigSamples (0) == multiples (3 * kStep, 16));
    CHECK (rec.trigSamples (1) == multiples (16 * kStep, 3));
    CHECK (rec.trigSamples (2) == multiples (5 * kStep, 9, 4 * kStep));

    for (const auto& e : rec.trigs (2))
        CHECK (e.step == 4);
}

TEST_CASE ("Sequencer scale sets the duration of a step", "[core][seq][scale]")
{
    struct Case
    {
        model::PatternScale scale;
        std::int64_t stepSamples;
        int count; // pas dans 2 s
    };

    for (const auto c : { Case { model::PatternScale::Two, 3000, 32 },
                          Case { model::PatternScale::ThreeHalves, 4000, 24 },
                          Case { model::PatternScale::One, 6000, 16 },
                          Case { model::PatternScale::ThreeQuarters, 8000, 12 },
                          Case { model::PatternScale::Half, 12000, 8 },
                          Case { model::PatternScale::OneEighth, 48000, 2 } })
    {
        model::Project project;
        auto& pattern = project.editPattern (0, 0);
        pattern.setScale (c.scale);
        addAllSteps (pattern, 0);

        SeqRun run;
        run.totalSamples = 2 * 48000;
        const auto rec = runSequencer (project, run);

        INFO ("echelle x" << model::scaleFactor (c.scale));
        CHECK (rec.trigSamples (0) == multiples (c.stepSamples, c.count));
    }
}

TEST_CASE ("Sequencer swing delays the odd steps of the grid", "[core][seq][swing]")
{
    struct Case
    {
        int swing;
        model::PatternScale scale;
        std::int64_t stepSamples;
        std::int64_t delay;
    };

    for (const auto c : { Case { 75, model::PatternScale::One, 6000, 3000 },
                          Case { 62, model::PatternScale::One, 6000, 1440 },
                          Case { 50, model::PatternScale::One, 6000, 0 },
                          Case { 75, model::PatternScale::ThreeQuarters, 8000, 4000 } })
    {
        model::Project project;
        auto& pattern = project.editPattern (0, 0);
        pattern.setSwing (c.swing);
        pattern.setScale (c.scale);
        addAllSteps (pattern, 0);

        for (const auto& blocks : { std::vector<int> { 512 }, std::vector<int> { 1, 37, 4096, 3 } })
        {
            SeqRun run;
            run.blockSizes = blocks;
            const auto trigs = runSequencer (project, run).trigs (0);

            INFO ("swing " << c.swing << ", blocs de " << blocks.size() << " tailles");
            REQUIRE (trigs.size() == static_cast<std::size_t> (48000 / c.stepSamples));

            for (const auto& e : trigs)
                CHECK (e.sample == e.tick * c.stepSamples + ((e.tick % 2) != 0 ? c.delay : 0));
        }
    }
}

TEST_CASE ("Sequencer gives each track its own swing", "[core][seq][swing]")
{
    model::Project project;
    auto& pattern = project.editPattern (0, 0);
    pattern.setSwing (75);
    pattern.setTrackSwing (1, 50); // droite, malgré le swing du pattern
    pattern.setTrackSwing (2, 62);

    for (int t = 0; t < 3; ++t)
        addAllSteps (pattern, t);

    pattern.step (2, 3).setMicroTiming (-6); // en avance d'un quart de pas, swing compris

    for (const auto& blocks : { std::vector<int> { 512 }, std::vector<int> { 1, 37, 4096, 3 } })
    {
        SeqRun run;
        run.blockSizes = blocks;
        const auto rec = runSequencer (project, run);
        constexpr std::int64_t kDelays[] = { 3000, 0, 1440 }; // suit le pattern, droite, 62 %

        for (int t = 0; t < 3; ++t)
        {
            const auto trigs = rec.trigs (t);
            REQUIRE (trigs.size() == 8);

            for (const auto& e : trigs)
            {
                const std::int64_t early = t == 2 && e.step == 3 ? 1500 : 0;
                CHECK (e.sample == e.tick * kStep + ((e.tick % 2) != 0 ? kDelays[t] : 0) - early);
            }
        }
    }

    CHECK (pattern.trackSwing (0) == 75);
    pattern.setTrackSwing (2, 90);
    CHECK (pattern.trackSwing (2) == 75);
    pattern.setTrackSwing (2, 0); // suit de nouveau le pattern
    CHECK (pattern.trackSwing (2) == 75);
    CHECK (pattern.tracks[2].swing == model::kFollowPatternSwing);
}

TEST_CASE ("Sequencer retrigs a note until the next trig of the track", "[core][seq][retrig]")
{
    model::Project project;
    auto& pattern = project.editPattern (0, 0);
    addTrigs (pattern, 0, { 0, 8 });
    pattern.step (0, 0).setLock (model::ParamId::RetrigCount, 3.0f);
    pattern.step (0, 0).setLock (model::ParamId::RetrigTime, 0.5f);
    addTrigs (pattern, 1, { 0, 2 });
    pattern.step (1, 0).setLock (model::ParamId::RetrigCount, 64.0f); // coupé par le pas 3
    pattern.step (1, 0).setLock (model::ParamId::RetrigTime, 0.75f);

    for (const auto& blocks : { std::vector<int> { 512 }, std::vector<int> { 1, 37, 4096, 3 } })
    {
        SeqRun run;
        run.blockSizes = blocks;
        run.totalSamples = 60000; // jusqu'au-delà du pas 9
        const auto rec = runSequencer (project, run);

        CHECK (rec.trigSamples (0) == std::vector<std::int64_t> { 0, 3000, 6000, 9000, 48000 });
        CHECK (rec.trigSamples (1) == std::vector<std::int64_t> { 0, 4500, 9000, 12000 });
    }
}

TEST_CASE ("Sequencer events do not depend on block size", "[core][seq]")
{
    model::Project project;
    auto& pattern = project.editPattern (0, 0);
    pattern.setSwing (67);
    pattern.setScale (model::PatternScale::ThreeHalves);
    pattern.setTrackLength (3, 7);
    addTrigs (pattern, 0, { 0, 3, 5, 8, 13 });
    addTrigs (pattern, 3, { 0, 1, 6 });
    addTrigs (pattern, kNumTracks - 1, { 15 });
    pattern.step (0, 3).setLock (model::ParamId::Gate, 0.5f);

    SeqRun regular;
    regular.totalSamples = 4 * 48000;
    SeqRun irregular = regular;
    irregular.blockSizes = { 1, 37, 512, 100, 4096, 3 };

    const auto a = runSequencer (project, regular).events;
    const auto b = runSequencer (project, irregular).events;

    CHECK (a.size() > 40);
    CHECK (a == b);
}

TEST_CASE ("Sequencer step index wraps negative ticks", "[core][seq]")
{
    CHECK (seq::Sequencer::stepOfTick (0, 16) == 0);
    CHECK (seq::Sequencer::stepOfTick (21, 16) == 5);
    CHECK (seq::Sequencer::stepOfTick (-1, 16) == 15);
    CHECK (seq::Sequencer::stepOfTick (-17, 16) == 15);
    CHECK (seq::Sequencer::stepOfTick (7, 3) == 1);
    CHECK (seq::Sequencer::stepOfTick (7, 0) == 0);
}

TEST_CASE ("Sequencer reports the current grid tick for the step display", "[core][seq][ui]")
{
    model::Project project;
    Transport transport;
    transport.prepare (48000.0);
    transport.setInternalTempo (120.0);
    seq::Sequencer sequencer;
    SeqRecorder recorder;

    transport.beginBlock (nullptr, 512);
    sequencer.process (transport, project, recorder);
    CHECK (sequencer.currentTick() == -1); // à l'arrêt

    transport.setInternalPlaying (true);
    std::int64_t done = 0;

    while (done < 5 * kStep + 10)
    {
        transport.beginBlock (nullptr, 500);
        sequencer.process (transport, project, recorder);
        done += 500;
    }

    CHECK (sequencer.currentTick() == 5);

    transport.setInternalPlaying (false);
    transport.beginBlock (nullptr, 500);
    sequencer.process (transport, project, recorder);
    CHECK (sequencer.currentTick() == -1);
}
