#include <catch2/catch_test_macros.hpp>

#include "PatternChangeSupport.h"

#include <decatrack/core/seq/Playlist.h>

#include <cmath>

// Changement de pattern synchronisé (module 2.8). 48 kHz, 120 BPM : un pas = 6000.
using namespace decatrack;
using decatrack::test::addTrigs;
using decatrack::test::Note;
using decatrack::test::notes;
using decatrack::test::play;
using decatrack::test::Run;
using decatrack::test::selectAt;
using decatrack::test::twoPatterns;

TEST_CASE ("Step units match the pattern scales", "[core][seq][banks]")
{
    for (int s = 0; s < model::kNumPatternScales; ++s)
    {
        const auto scale = static_cast<model::PatternScale> (s);
        const double expected = model::kBaseStepPpq / model::scaleFactor (scale) * static_cast<double> (seq::kUnitsPerQuarter);
        CHECK (std::abs (seq::stepUnits (scale) - expected) < 1.0e-9);
    }
}

TEST_CASE ("A new pattern waits for the end of the current one", "[core][seq][banks]")
{
    Run run;
    run.total = 120000;
    run.before = selectAt (30000, { 1, {} });
    auto result = play (twoPatterns(), run);

    const std::vector<Note> expected { { 0, 0, 0 }, { 24000, 0, 4 }, { 48000, 0, 8 }, { 72000, 0, 12 },
                                       { 96000, 1, 0 }, { 108000, 1, 2 } };
    CHECK (notes (result.recorder, 0) == expected);
    CHECK (result.sequencer.currentPatternId() == 1);
    CHECK_FALSE (result.sequencer.changePending());

    // En attente entre la demande et la fin du pattern.
    CHECK_FALSE (result.pending.front());
    CHECK (result.pending[30000 / 512 + 1]);
}

TEST_CASE ("The selection applies at once when the transport starts", "[core][seq][banks]")
{
    auto project = twoPatterns();
    project.setSelection ({ 1, {} });
    Run run;
    run.total = 24000;

    CHECK (notes (play (project, run).recorder, 0) == std::vector<Note> { { 0, 1, 0 }, { 12000, 1, 2 } });
}

TEST_CASE ("A new pattern with another length and scale starts at its first step", "[core][seq][banks]")
{
    auto project = twoPatterns();
    project.editPattern (0, 0).setLength (12);
    project.editPattern (0, 1).setScale (model::PatternScale::Two); // un pas = 3000

    Run run;
    run.total = 80000;
    run.before = selectAt (1000, { 1, {} });

    const std::vector<Note> expected { { 0, 0, 0 }, { 24000, 0, 4 }, { 48000, 0, 8 }, { 72000, 1, 0 }, { 78000, 1, 2 } };
    CHECK (notes (play (project, run).recorder, 0) == expected);
}

TEST_CASE ("A host jump anchors the pattern on the song start again", "[core][seq][banks]")
{
    auto project = twoPatterns();
    project.editPattern (0, 0).setLength (12);
    project.editPattern (0, 1).setLength (16);

    // A02 démarre à l'échantillon 72000 (ancre au pas 12) ; à 120000, saut de l'hôte au pas 64 du morceau.
    Run run;
    run.total = 150000;
    run.blocks = { 500 };
    run.before = selectAt (1000, { 1, {} });
    run.hostPpq = [] (std::int64_t now)
    {
        return now < 120000 ? static_cast<double> (now) / 24000.0 : 16.0 + static_cast<double> (now - 120000) / 24000.0;
    };

    const auto played = notes (play (project, run).recorder, 0);
    const std::vector<Note> expected { { 0, 0, 0 },      { 24000, 0, 4 }, { 48000, 0, 8 },  { 72000, 1, 0 },
                                       { 84000, 1, 2 },  { 120000, 1, 0 }, { 132000, 1, 2 } };
    CHECK (played == expected);
}

TEST_CASE ("Early micro-timing of the next pattern plays before the change", "[core][seq][banks]")
{
    auto project = twoPatterns();
    project.editPattern (0, 0).step (0, 0).setMicroTiming (-6); // ne doit pas jouer au changement
    project.editPattern (0, 1).step (0, 0).setMicroTiming (-12);

    Run run;
    run.total = 100000;
    run.before = selectAt (1000, { 1, {} });
    const auto played = notes (play (project, run).recorder, 0);

    REQUIRE (played.size() == 5);
    CHECK (played.back() == Note { 93000, 1, 0 }); // 96000 - un demi-pas
}

TEST_CASE ("A late trig of the old pattern still plays after the change", "[core][seq][banks]")
{
    auto project = twoPatterns();
    auto& first = project.editPattern (0, 0);
    first.setSwing (model::kMaxSwing);          // pas impairs en retard d'un demi-pas
    addTrigs (first, 0, { 15 });
    first.step (0, 15).setMicroTiming (model::kMaxMicroTiming); // et de 23/24 de pas

    Run run;
    run.total = 100000;
    run.before = selectAt (1000, { 1, {} });
    const auto played = notes (play (project, run).recorder, 0);

    REQUIRE (played.size() == 6);
    CHECK (played[4] == Note { 96000, 1, 0 });
    CHECK (played[5] == Note { 90000 + 3000 + 5750, 0, 15 });
}

TEST_CASE ("Every trig comes with the part of its pattern", "[core][seq][banks]")
{
    auto project = twoPatterns();
    project.editPattern (0, 1).setPartIndex (1);
    project.editPart (0, 1).track (0).setParam (model::ParamId::Pitch, 5.0f);

    Run run;
    run.total = 120000;
    run.before = selectAt (1000, { 1, {} });
    const auto trigs = play (project, run).recorder.trigs (0);

    REQUIRE (trigs.size() == 6);
    CHECK (trigs[3].note == 60);
    CHECK (trigs[4].note == 65);
}
