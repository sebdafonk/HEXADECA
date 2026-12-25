#include <catch2/catch_test_macros.hpp>

#include "PatternChangeSupport.h"


// Chaînes de patterns (module 2.8). 48 kHz, 120 BPM : un pas = 6000.
using namespace decatrack;
using decatrack::test::addTrigs;
using decatrack::test::Note;
using decatrack::test::notes;
using decatrack::test::play;
using decatrack::test::Run;
using decatrack::test::selectAt;
using decatrack::test::twoPatterns;

TEST_CASE ("A chain plays its patterns in order and loops", "[core][seq][banks]")
{
    auto project = twoPatterns();
    project.editPattern (0, 1).setLength (8);
    project.setSelection ({ 0, { 0, 1, 1 } }); // 16 + 8 + 8 pas

    Run run;
    run.total = 200000;
    const auto result = play (project, run);

    const std::vector<Note> expected { { 0, 0, 0 },       { 24000, 0, 4 },  { 48000, 0, 8 },  { 72000, 0, 12 },
                                       { 96000, 1, 0 },   { 108000, 1, 2 }, { 144000, 1, 0 }, { 156000, 1, 2 },
                                       { 192000, 0, 0 } };
    CHECK (notes (result.recorder, 0) == expected);
    CHECK (result.sequencer.chainPosition() == 0);
}

TEST_CASE ("A chain follows the host position", "[core][seq][banks]")
{
    auto project = twoPatterns();
    project.editPattern (0, 1).setLength (8);
    project.setSelection ({ 0, { 0, 1 } }); // 24 pas = 6 noires par cycle

    // Départ au pas 18 de la chaîne (pas 2 de A02), au troisième cycle.
    Run run;
    run.total = 54000;
    run.hostPpq = [] (std::int64_t now) { return 2 * 6.0 + 4.5 + static_cast<double> (now) / 24000.0; };

    const std::vector<Note> expected { { 0, 1, 2 }, { 36000, 0, 0 } };
    CHECK (notes (play (project, run).recorder, 0) == expected);
}

TEST_CASE ("Trig conditions count the passes of each pattern of a chain", "[core][seq][banks]")
{
    model::Project project;

    for (int p = 0; p < 2; ++p)
    {
        auto& pattern = project.editPattern (0, p);
        pattern.setLength (4);
        addTrigs (pattern, 0, { 0 });
        addTrigs (pattern, 1, { 1 });
        pattern.step (0, 0).condition = { model::ConditionType::Ratio, 2, 2 }; // un passage sur deux, le 2e
        pattern.step (1, 1).condition = { model::ConditionType::First, 0, 0 };
    }

    project.setSelection ({ 0, { 0, 1 } });
    Run run;
    run.total = 4 * 48000; // quatre cycles de 8 pas

    const auto result = play (project, run);
    // T1 (2:2) : deuxième et quatrième passage de chacun des deux patterns.
    const std::vector<Note> ratio { { 48000, 0, 0 }, { 72000, 1, 0 }, { 144000, 0, 0 }, { 168000, 1, 0 } };
    CHECK (notes (result.recorder, 0) == ratio);
    // T2 (1ST) : premier passage de chaque pattern seulement.
    CHECK (notes (result.recorder, 1) == std::vector<Note> { { 6000, 0, 1 }, { 30000, 1, 1 } });
}

TEST_CASE ("Chains and pattern changes do not depend on block size", "[core][seq][banks]")
{
    auto project = twoPatterns();
    project.editPattern (0, 1).setScale (model::PatternScale::ThreeHalves);
    project.editPattern (0, 1).setSwing (62);
    project.editPattern (0, 1).step (0, 0).setMicroTiming (-9);
    project.editPattern (1, 0).setLength (7);
    addTrigs (project.editPattern (1, 0), 0, { 1, 6 });
    project.editPattern (1, 0).step (0, 6).setMicroTiming (7);
    project.setSelection ({ 0, { 0, 1, model::patternId (1, 0), 1 } });

    Run run;
    run.total = 480000;
    const auto regular = play (project, run);
    run.blocks = { 1, 37, 512, 100, 4096, 3 };
    const auto irregular = play (project, run);

    CHECK (regular.recorder.trigs (0).size() >= 20);
    CHECK (regular.recorder.events == irregular.recorder.events);
}

TEST_CASE ("A fixed pattern ignores the project selection", "[core][seq][banks]")
{
    auto project = twoPatterns();
    project.setSelection ({ 0, { 0, 1 } });

    Transport transport;
    transport.prepare (48000.0);
    transport.setInternalPlaying (true);
    seq::Sequencer sequencer;
    sequencer.setPattern (0, 1);
    test::SeqRecorder recorder;
    transport.beginBlock (nullptr, 512);
    sequencer.process (transport, project, recorder);

    REQUIRE (recorder.events.size() >= 1);
    CHECK (recorder.events.front().pattern == 1);
}
