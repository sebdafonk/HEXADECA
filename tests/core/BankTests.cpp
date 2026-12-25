#include <catch2/catch_test_macros.hpp>

#include <decatrack/core/model/ProjectSerializer.h>
#include <decatrack/core/sample/SampleManager.h>
#include <decatrack/core/serial/ByteStream.h>
#include <decatrack/core/session/BankEditing.h>
#include <decatrack/core/session/ProjectSession.h>

#include <memory>

// Sélection de pattern, format, undo et édition des banks et des parts (module 2.8).
using namespace decatrack;
using namespace decatrack::session;

namespace
{
    sample::SampleManagerConfig manualConfig()
    {
        sample::SampleManagerConfig config;
        config.cache = std::make_shared<sample::SampleCache>();
        config.startThreads = false;
        return config;
    }
}

TEST_CASE ("Pattern selection is normalised", "[core][model][banks]")
{
    using model::normalisedSelection;

    CHECK (normalisedSelection ({ -1, {} }) == model::PatternSelection {});
    CHECK (normalisedSelection ({ model::kNumPatternIds, {} }) == model::PatternSelection {});
    CHECK (normalisedSelection ({ 3, {} }).pattern == 3);

    const auto chain = normalisedSelection ({ 9, { 4, -2, 5, model::kNumPatternIds } });
    CHECK (chain.pattern == 4);
    CHECK (chain.chain == std::vector<int> { 4, 5 });

    CHECK (normalisedSelection ({ 0, { 7 } }) == model::PatternSelection { 7, {} });

    const std::vector<int> tooLong (static_cast<std::size_t> (model::kMaxChainLength) + 10, 2);
    CHECK (static_cast<int> (normalisedSelection ({ 0, tooLong }).chain.size()) == model::kMaxChainLength);
}

TEST_CASE ("Project format keeps the selected pattern and the chain", "[core][model][banks]")
{
    model::Project project;
    const auto plain = model::saveProject (project);

    project.setSelection ({ model::patternId (15, 15), {} });
    auto loaded = model::loadProject (model::saveProject (project));
    REQUIRE (loaded.ok());
    CHECK (loaded.project == project);

    project.setSelection ({ 0, { 0, 17, 0, model::patternId (15, 15) } });
    loaded = model::loadProject (model::saveProject (project));
    REQUIRE (loaded.ok());
    CHECK (loaded.project.selection == project.selection);

    // Sélection par défaut : rien d'écrit (même octets qu'avant le module).
    project.setSelection ({});
    CHECK (model::saveProject (project) == plain);

    // Identifiants hors limites : ignorés.
    auto bytes = plain;
    serial::ByteWriter w (bytes);
    const auto marker = w.beginChunk (serial::makeTag ('C', 'H', 'A', 'N'));
    w.u16 (2);
    w.u16 (999);
    w.u16 (3);
    w.endChunk (marker);
    loaded = model::loadProject (bytes);
    REQUIRE (loaded.ok());
    CHECK (loaded.project.selection.chain == std::vector<int> { 2, 3 });
}

TEST_CASE ("Selecting a pattern is not an undo step", "[core][session][banks]")
{
    rt::SnapshotExchange<model::Project> exchange;
    sample::SampleManager samples { manualConfig() };
    ProjectSession session { exchange, samples };

    CHECK (session.perform ("trig", [] (model::Project& p) { toggleTrig (p, {}, 0, 0); }));
    const auto revision = session.revision();

    CHECK (session.select ({ 5, {} }));
    CHECK_FALSE (session.select ({ 5, {} }));
    CHECK (session.revision() > revision);
    CHECK (exchange.acquireLatest()->selection.pattern == 5);
    CHECK (session.getHistory().undoSize() == 1);
    CHECK (session.getHistory().undoLabel() == "trig");

    // Undo et redo gardent la sélection courante.
    CHECK (session.undo());
    CHECK (session.current().selection.pattern == 5);
    CHECK_FALSE (session.current().pattern (0, 0).step (0, 0).hasTrig());
    CHECK (session.select ({ 0, { 1, 2 } }));
    CHECK (session.redo());
    CHECK (session.current().selection.chain == std::vector<int> { 1, 2 });
    CHECK (session.current().pattern (0, 0).step (0, 0).hasTrig());

    // L'hôte rappelle la sélection enregistrée.
    const auto state = session.save();
    CHECK (session.select ({}));
    CHECK (session.load (state) == model::LoadError::None);
    CHECK (session.current().selection.chain == std::vector<int> { 1, 2 });
    session.collectGarbage();
}

TEST_CASE ("Pattern names and chain text", "[core][session][banks]")
{
    CHECK (patternName (0) == "A01");
    CHECK (patternName (model::patternId (1, 9)) == "B10");
    CHECK (patternName (model::kNumPatternIds - 1) == "P16");
    CHECK (formatChain ({ 0, 1, 16 }, 6) == "A01 A02 B01");
    CHECK (formatChain ({ 0, 1, 2, 3 }, 2) == "+2 A03 A04");
    CHECK (patternIdOf (refOfId (37)) == 37);
}

TEST_CASE ("Banks report their trigs and patterns change part", "[core][session][banks]")
{
    model::Project project;
    CHECK_FALSE (bankHasTrigs (project, 2));
    toggleTrig (project, { 2, 3 }, 0, 0);
    CHECK (bankHasTrigs (project, 2));
    CHECK (patternHasTrigs (project, model::patternId (2, 3)));
    CHECK_FALSE (patternHasTrigs (project, model::patternId (2, 4)));

    CHECK (setPatternPart (project, { 2, 3 }, 2));
    CHECK (project.pattern (2, 3).partIndex == 2);
    CHECK_FALSE (setPatternPart (project, { 2, 3 }, 2));
    CHECK_FALSE (setPatternPart (project, { 2, 3 }, model::kPartsPerBank));
}

TEST_CASE ("Patterns and parts can be copied, pasted and cleared", "[core][session][banks]")
{
    model::Project project;
    toggleTrig (project, { 0, 0 }, 1, 5);
    setPatternPart (project, { 0, 0 }, 1);
    project.editPart (0, 1).track (1).sampleSlot = 3;

    Clipboard clipboard;
    CHECK_FALSE (pastePattern (project, { 0, 1 }, clipboard));
    CHECK_FALSE (pastePart (project, 0, 0, clipboard));
    copyPattern (project, { 0, 0 }, clipboard);

    // Même bank : le pattern, qui retrouve sa part.
    CHECK (pastePattern (project, { 0, 1 }, clipboard));
    CHECK (project.pattern (0, 1) == project.pattern (0, 0));
    CHECK_FALSE (pastePattern (project, { 0, 1 }, clipboard));

    // Autre bank à part vierge : la part suit ; une part déjà réglée n'est pas écrasée.
    CHECK (pastePattern (project, { 3, 0 }, clipboard));
    CHECK (project.part (3, 1).track (1).sampleSlot == 3);
    project.editPart (4, 1).track (1).sampleSlot = 9;
    CHECK (pastePattern (project, { 4, 0 }, clipboard));
    CHECK (project.part (4, 1).track (1).sampleSlot == 9);

    CHECK (clearPattern (project, { 0, 1 }));
    CHECK_FALSE (project.pattern (0, 1).step (1, 5).hasTrig());
    CHECK (project.pattern (0, 1).partIndex == 1); // garde sa part
    CHECK_FALSE (clearPattern (project, { 0, 1 }));

    copyPart (project, 0, 1, clipboard);
    CHECK (pastePart (project, 0, 2, clipboard));
    CHECK (project.part (0, 2) == project.part (0, 1));
    CHECK (clearPart (project, 0, 2));
    CHECK (project.part (0, 2) == model::Part {});
    CHECK_FALSE (clearPart (project, 0, 2));
}
