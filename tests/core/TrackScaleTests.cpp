#include <catch2/catch_test_macros.hpp>

#include "PatternChangeSupport.h"

#include <decatrack/core/model/ProjectSerializer.h>

// Vitesse propre d'une piste, longueur maitresse infinie et chainage apres N pas (2026-12-19).
// 48 kHz, 120 BPM : un pas a l'echelle 1 = 6000 echantillons.
using namespace decatrack;
using decatrack::test::addAllSteps;
using decatrack::test::addTrigs;
using decatrack::test::multiples;
using decatrack::test::Note;
using decatrack::test::notes;
using decatrack::test::play;
using decatrack::test::Run;
using decatrack::test::runSequencer;
using decatrack::test::SeqRun;

TEST_CASE ("A track follows the scale of the pattern unless it has its own speed", "[core][seq][scale]")
{
    model::Pattern pattern;
    CHECK (pattern.followsScale (0));
    CHECK (pattern.trackScale (0) == model::PatternScale::One);

    pattern.setScale (model::PatternScale::Half);
    CHECK (pattern.trackScale (3) == model::PatternScale::Half);

    pattern.setTrackScale (3, static_cast<int> (model::PatternScale::Two));
    CHECK_FALSE (pattern.followsScale (3));
    CHECK (pattern.trackScale (3) == model::PatternScale::Two);
    CHECK (pattern.trackStepPpq (3) == 0.125);
    CHECK (pattern.followsScale (2));

    pattern.setTrackScale (3, -5);
    CHECK (pattern.followsScale (3));
    pattern.setTrackScale (3, 99);
    CHECK (pattern.trackScale (3) == model::PatternScale::Two); // borne
}

TEST_CASE ("Each track plays at its own speed", "[core][seq][scale]")
{
    model::Project project;
    auto& pattern = project.editPattern (0, 0);
    addAllSteps (pattern, 0);
    addAllSteps (pattern, 1);
    addAllSteps (pattern, 2);
    pattern.setTrackScale (1, static_cast<int> (model::PatternScale::Two));
    pattern.setTrackScale (2, static_cast<int> (model::PatternScale::OneEighth));

    SeqRun run;
    run.totalSamples = 96000;
    const auto rec = runSequencer (project, run);

    CHECK (rec.trigSamples (0) == multiples (6000, 16));
    CHECK (rec.trigSamples (1) == multiples (3000, 32));
    CHECK (rec.trigSamples (2) == multiples (48000, 2));

    // Le pas de la piste suit sa vitesse : 16 pas joues deux fois dans le passage.
    const auto fast = rec.trigs (1);
    REQUIRE (fast.size() == 32);
    CHECK (fast[0].step == 0);
    CHECK (fast[15].step == 15);
    CHECK (fast[16].step == 0);
    CHECK (rec.trigs (2)[1].step == 1);
}

TEST_CASE ("A track speed keeps the gate in steps of the track", "[core][seq][scale]")
{
    model::Project project;
    auto& pattern = project.editPattern (0, 0);
    addTrigs (pattern, 0, { 0 });
    pattern.setTrackScale (0, static_cast<int> (model::PatternScale::Half));

    SeqRun run;
    run.totalSamples = 24000;
    const auto fast = runSequencer (project, run);

    project.editPattern (0, 0).setTrackScale (0, model::kFollowPatternScale);
    const auto normal = runSequencer (project, run);
    REQUIRE (fast.trigs (0).size() >= 1);
    REQUIRE (normal.trigs (0).size() >= 1);
    CHECK (fast.trigs (0)[0].gate == 2 * normal.trigs (0)[0].gate); // un pas = 2 fois plus long
}

TEST_CASE ("Track speed with swing, micro-timing and early trigs", "[core][seq][scale]")
{
    model::Project project;
    auto& pattern = project.editPattern (0, 0);
    addTrigs (pattern, 0, { 0, 1, 2, 3 });
    pattern.setTrackScale (0, static_cast<int> (model::PatternScale::Two)); // pas de 3000
    pattern.setTrackSwing (0, 66);                                          // retard d'un pas impair : 0.32 pas
    pattern.step (0, 2).microTiming = -12;                                  // demi-pas en avance
    pattern.step (0, 3).microTiming = 12;                                   // demi-pas en retard

    SeqRun run;
    run.totalSamples = 12000;
    const auto samples = runSequencer (project, run).trigSamples (0);

    // 0 ; 3000 + swing 960 ; 6000 - 1500 ; 9000 + swing 960 + 1500.
    CHECK (samples == std::vector<std::int64_t> { 0, 3960, 4500, 11460 });
}

TEST_CASE ("Track speed does not depend on the block size", "[core][seq][scale]")
{
    model::Project project;
    auto& pattern = project.editPattern (0, 0);
    addAllSteps (pattern, 0);
    addAllSteps (pattern, 1);
    pattern.setTrackScale (1, static_cast<int> (model::PatternScale::ThreeQuarters));
    pattern.step (1, 3).microTiming = -7;
    pattern.setTrackSwing (1, 58);

    SeqRun a, b;
    a.totalSamples = b.totalSamples = 200000;
    b.blockSizes = { 77, 301, 1024, 13 };
    const auto first = runSequencer (project, a);
    const auto second = runSequencer (project, b);
    CHECK (first.trigSamples (1) == second.trigSamples (1));
    CHECK (first.trigSamples (0) == second.trigSamples (0));
}

TEST_CASE ("Track speed follows the host position", "[core][seq][scale][host]")
{
    model::Project project;
    auto& pattern = project.editPattern (0, 0);
    addAllSteps (pattern, 0);
    pattern.setTrackScale (0, static_cast<int> (model::PatternScale::Two)); // pas de 3000

    SeqRun run;
    run.totalSamples = 12000;
    run.hostStartPpq = 1.0; // 24000 echantillons plus loin : un pas de piste tombe a 0
    const auto samples = runSequencer (project, run).trigSamples (0);
    CHECK (samples == multiples (3000, 4));
}

TEST_CASE ("Chain after N steps moves to the next pattern early", "[core][seq][chain]")
{
    auto project = decatrack::test::twoPatterns(); // A01 : pas 0, 4, 8, 12 ; A02 : pas 0, 2
    project.editPattern (0, 0).setChainAfter (8);
    project.setSelection ({ 0, { 0, 1 } });

    Run run;
    run.total = 120000;
    const auto result = play (project, run);

    // A01 ne joue que 8 pas (48000), puis A02 (16 pas), puis A01 repart.
    std::vector<Note> first;

    for (const auto& n : notes (result.recorder, 0))
        if (n.sample < 120000)
            first.push_back (n);

    CHECK (first == std::vector<Note> { { 0, 0, 0 }, { 24000, 0, 4 }, { 48000, 1, 0 }, { 60000, 1, 2 } });
}

TEST_CASE ("Chain after more than the length counts as the length", "[core][seq][chain]")
{
    model::Pattern pattern;
    pattern.setLength (8);
    pattern.setChainAfter (32);
    CHECK (pattern.playSteps() == 8);
    pattern.setChainAfter (3);
    CHECK (pattern.playSteps() == 3);
    pattern.setInfinite (true);
    CHECK (pattern.playSteps() == 3);
    pattern.setChainAfter (0);
    CHECK (pattern.playSteps() == model::kInfiniteSteps);
    pattern.setChainAfter (999999);
    CHECK (pattern.chainAfter == model::kMaxChainAfter);
}

TEST_CASE ("An infinite master length never changes pattern by itself", "[core][seq][chain]")
{
    auto project = decatrack::test::twoPatterns();
    project.editPattern (0, 0).setInfinite (true);
    project.setSelection ({ 0, { 0, 1 } });

    Run run;
    run.total = 400000; // bien plus qu'une chaine de 16 + 16 pas
    const auto result = play (project, run);

    for (const auto& n : notes (result.recorder, 0))
        CHECK (n.pattern == 0);

    // A01 joue ses 16 pas en boucle, sans s'arreter.
    CHECK (notes (result.recorder, 0).size() == 4 * 4 + 1); // 4 tours complets, puis le premier trig du suivant
}

TEST_CASE ("An infinite pattern with a chain count moves on", "[core][seq][chain]")
{
    auto project = decatrack::test::twoPatterns();
    auto& first = project.editPattern (0, 0);
    first.setInfinite (true);
    first.setChainAfter (20); // 20 pas : au-dela de la longueur 16, la boucle continue
    project.setSelection ({ 0, { 0, 1 } });

    Run run;
    run.total = 180000;
    const auto played = notes (play (project, run).recorder, 0);

    // A01 : 20 pas = 120000 echantillons (pas 0, 4, 8, 12, puis 0 du second tour...), puis A02.
    bool sawSecond = false;

    for (const auto& n : played)
        if (n.pattern == 1)
        {
            CHECK (n.sample >= 120000);
            sawSecond = true;
        }

    CHECK (sawSecond);
}

TEST_CASE ("Speed, infinite length and chain count are saved", "[core][seq][model]")
{
    model::Project project;
    auto& pattern = project.editPattern (0, 5);
    pattern.setTrackScale (4, static_cast<int> (model::PatternScale::OneQuarter));
    pattern.setInfinite (true);
    pattern.setChainAfter (24);

    const auto loaded = model::loadProject (model::saveProject (project));
    REQUIRE (loaded.ok());
    const auto& back = loaded.project.pattern (0, 5);
    CHECK (back.trackScale (4) == model::PatternScale::OneQuarter);
    CHECK_FALSE (back.followsScale (4));
    CHECK (back.followsScale (3));
    CHECK (back.infinite);
    CHECK (back.chainAfter == 24);
    CHECK (loaded.project == project);

    // Aux reglages par defaut, rien de plus dans le fichier.
    CHECK (model::saveProject (model::Project()) == model::saveProject (model::Project()));
}

TEST_CASE ("An infinite pattern gives way to a requested change at its length", "[core][seq][chain]")
{
    auto project = decatrack::test::twoPatterns(); // A01 : pas 0, 4, 8, 12 ; A02 : pas 0, 2
    project.editPattern (0, 0).setInfinite (true);
    project.editPattern (0, 0).setLength (8);

    Run run;
    run.total = 200000;
    run.before = decatrack::test::selectAt (30000, { 1, {} }); // A02 demande a 30000 : A01 est au pas 5
    const auto result = play (project, run);
    const auto played = notes (result.recorder, 0);

    // A01 joue 0, 4, puis A02 prend la suite a la fin de la longueur 8 (48000).
    REQUIRE (played.size() >= 4);
    CHECK (played[0] == Note { 0, 0, 0 });
    CHECK (played[1] == Note { 24000, 0, 4 });
    CHECK (played[2] == Note { 48000, 1, 0 });
    CHECK (played[3] == Note { 60000, 1, 2 });
}
