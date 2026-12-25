#include <catch2/catch_test_macros.hpp>

#include <AllocationTracker.h>
#include <decatrack/core/model/ProjectHistory.h>
#include <decatrack/core/rt/SnapshotExchange.h>

#include <memory>

using namespace decatrack;
using namespace decatrack::model;
using decatrack::test::ScopedAllocationCounter;

namespace
{
    auto setTrig (int track, int step, TrigType type = TrigType::Sample)
    {
        return [=] (Project& p) { p.editPattern (0, 0).step (track, step).trig = type; };
    }
}

TEST_CASE ("ProjectHistory undo and redo restore previous states", "[core][model][undo]")
{
    ProjectHistory history;
    const Project empty = history.current();

    CHECK_FALSE (history.canUndo());
    CHECK (history.perform ("Trig 1", setTrig (0, 0)));
    const Project afterFirst = history.current();
    CHECK (history.perform ("Trig 2", setTrig (1, 4)));
    const Project afterSecond = history.current();

    CHECK (history.undoSize() == 2);
    CHECK (history.undoLabel() == "Trig 2");

    CHECK (history.undo());
    CHECK (history.current() == afterFirst);
    CHECK (history.redoLabel() == "Trig 2");

    CHECK (history.undo());
    CHECK (history.current() == empty);
    CHECK_FALSE (history.undo());

    CHECK (history.redo());
    CHECK (history.redo());
    CHECK (history.current() == afterSecond);
    CHECK_FALSE (history.redo());
}

TEST_CASE ("ProjectHistory clears redo after a new edit", "[core][model][undo]")
{
    ProjectHistory history;
    history.perform ("A", setTrig (0, 0));
    history.perform ("B", setTrig (0, 1));
    history.undo();
    REQUIRE (history.canRedo());

    history.perform ("C", setTrig (0, 2));
    CHECK_FALSE (history.canRedo());
    CHECK (history.undoLabel() == "C");
}

TEST_CASE ("ProjectHistory ignores edits that change nothing", "[core][model][undo]")
{
    ProjectHistory history;
    const auto revision = history.revision();

    CHECK_FALSE (history.perform ("Rien", [] (Project&) {}));
    CHECK_FALSE (history.perform ("Meme canal", [] (Project& p) { p.setTrackMidiChannel (0, defaultTrackMidiChannel (0)); }));

    CHECK_FALSE (history.canUndo());
    CHECK (history.revision() == revision);
}

TEST_CASE ("ProjectHistory merges edits with the same merge id", "[core][model][undo]")
{
    ProjectHistory history;

    // Un geste d'encodeur : plusieurs valeurs, une seule étape d'undo.
    for (int value = 100; value <= 140; value += 10)
        history.perform ("Tempo", [value] (Project& p) { p.setTempo (value); }, 42);

    CHECK (history.current().tempo == 140.0);
    CHECK (history.undoSize() == 1);

    // Un autre geste avec un autre identifiant : nouvelle étape.
    history.perform ("Tempo", [] (Project& p) { p.setTempo (90.0); }, 43);
    CHECK (history.undoSize() == 2);

    history.undo();
    CHECK (history.current().tempo == 140.0);
    history.undo();
    CHECK (history.current().tempo == kDefaultTempo);

    // Après un undo, le même identifiant ne fusionne plus avec l'étape annulée.
    history.redo();
    history.perform ("Tempo", [] (Project& p) { p.setTempo (60.0); }, 42);
    CHECK (history.undoSize() == 2);
}

TEST_CASE ("ProjectHistory keeps at most maxUndoSteps", "[core][model][undo]")
{
    ProjectHistory history ({}, 3);

    for (int s = 0; s < 10; ++s)
        history.perform ("Trig", setTrig (0, s));

    CHECK (history.undoSize() == 3);

    while (history.undo()) {}

    // Les 7 premiers trigs sont hors de l'historique.
    CHECK (history.current().pattern (0, 0).step (0, 6).hasTrig());
    CHECK_FALSE (history.current().pattern (0, 0).step (0, 7).hasTrig());
}

TEST_CASE ("ProjectHistory reset replaces the project and clears history", "[core][model][undo]")
{
    ProjectHistory history;
    history.perform ("A", setTrig (0, 0));
    const auto revision = history.revision();

    Project loaded;
    loaded.name = "Charge";
    history.reset (loaded);

    CHECK (history.current() == loaded);
    CHECK_FALSE (history.canUndo());
    CHECK_FALSE (history.canRedo());
    CHECK (history.revision() > revision);
}

TEST_CASE ("Undo history shares unchanged patterns", "[core][model][undo][cow]")
{
    ProjectHistory history;
    history.perform ("A", setTrig (0, 0));

    const Bank& before = history.current().banks[0];
    const Cow<Pattern> untouched = before.patterns[1];

    history.perform ("B", [] (Project& p) { p.editPattern (0, 0).step (2, 2).trig = TrigType::Lock; });

    // Seul le pattern modifié a été copié.
    CHECK (history.current().banks[0].patterns[1].sharesWith (untouched));
}

TEST_CASE ("Project is published to the audio thread without allocation", "[core][model][rt]")
{
    ProjectHistory history;
    rt::SnapshotExchange<Project> exchange;

    history.perform ("Trig", setTrig (3, 7));
    history.perform ("Canal", [] (Project& p) { p.setTrackMidiChannel (3, 12); });
    exchange.publish (std::make_unique<Project> (history.current()));

    // L'historique modifie ensuite le projet : l'état publié ne bouge pas.
    history.perform ("Trig", setTrig (3, 7, TrigType::Lock));

    int trigs = 0;
    int channel = 0;

    {
        ScopedAllocationCounter counter;

        const Project* audio = exchange.acquireLatest();

        if (audio != nullptr)
        {
            const auto& pattern = audio->pattern (0, 0);

            for (int t = 0; t < kNumTracks; ++t)
                for (int s = 0; s < pattern.length; ++s)
                    trigs += pattern.step (t, s).trig == TrigType::Sample ? 1 : 0;

            channel = audio->trackMidiChannel (3);
        }

        CHECK (counter.allocations() == 0);
    }

    CHECK (trigs == 1);
    CHECK (channel == 12);

    // Nouvelle publication : l'ancien état est rendu puis détruit côté écrivain.
    exchange.publish (std::make_unique<Project> (history.current()));
    const Project* latest = exchange.acquireLatest();
    REQUIRE (latest != nullptr);
    CHECK (latest->pattern (0, 0).step (3, 7).trig == TrigType::Lock);
    CHECK (exchange.collectGarbage() == 1);
}
