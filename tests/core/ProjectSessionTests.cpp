#include <catch2/catch_test_macros.hpp>

#include "AudioFileBuilder.h"

#include <decatrack/core/session/PatternEditing.h>
#include <decatrack/core/session/ProjectSession.h>
#include <decatrack/core/sample/SampleOverview.h>

using namespace decatrack;
using namespace decatrack::session;

namespace
{
    std::filesystem::path writeSound (const test::TempDir& dir, const std::string& name, std::int64_t frames)
    {
        return dir.write (name, test::buildAudioFile (test::makeTestSignal (1, frames),
                                                      { test::Container::Wav, 16, false, "", 48000.0 }));
    }

    sample::SampleManagerConfig manualConfig()
    {
        sample::SampleManagerConfig config;
        config.cache = std::make_shared<sample::SampleCache>();
        config.startThreads = false;
        return config;
    }

    // Banc : session + échange + gestionnaire de samples en mode manuel ; « audio » lit le projet publié.
    struct Rig
    {
        rt::SnapshotExchange<model::Project> exchange;
        sample::SampleManager samples { manualConfig() };
        ProjectSession session { exchange, samples };

        const model::Project& audioProject() { return *exchange.acquireLatest(); }
    };
}

TEST_CASE ("Session publishes every change to the audio side", "[core][session]")
{
    Rig rig;
    CHECK (rig.audioProject() == model::Project {});

    CHECK (rig.session.perform ("trig", [] (model::Project& p) { toggleTrig (p, {}, 0, 4); }));
    CHECK (rig.audioProject().pattern (0, 0).step (0, 4).hasTrig());

    // Rien ne change : pas de nouvelle étape, rien de publié.
    const auto revision = rig.session.revision();
    CHECK_FALSE (rig.session.perform ("rien", [] (model::Project&) {}));
    CHECK (rig.session.revision() == revision);

    CHECK (rig.session.undo());
    CHECK_FALSE (rig.audioProject().pattern (0, 0).step (0, 4).hasTrig());
    CHECK (rig.session.redo());
    CHECK (rig.audioProject().pattern (0, 0).step (0, 4).hasTrig());
    CHECK_FALSE (rig.session.redo());

    rig.session.collectGarbage();
}

TEST_CASE ("Session loads and unloads the samples named by the project", "[core][session][samples]")
{
    const test::TempDir dir ("session_samples");
    const auto kick = writeSound (dir, "kick.wav", 1200);
    const auto snare = writeSound (dir, "snare.wav", 800);
    Rig rig;

    int slot = -1;
    rig.session.perform ("charger", [&] (model::Project& p) { slot = assignFlexSample (p, {}, 1, utf8FromPath (kick)); });
    REQUIRE (slot == 0);
    CHECK (rig.samples.status (sample::SlotKind::Flex, 0).state == sample::SlotState::Loading);

    REQUIRE (rig.samples.waitUntilIdle());
    const auto status = rig.samples.status (sample::SlotKind::Flex, 0);
    CHECK (status.state == sample::SlotState::Ready);
    CHECK (status.numFrames == 1200);
    CHECK (status.overview.size() == static_cast<std::size_t> (sample::kOverviewColumns));
    CHECK (rig.samples.acquireSlots()->flexSample (0) != nullptr);
    CHECK (rig.audioProject().partForPattern (0, 0).track (1).sampleSlot == 0);

    // Remplacement sur place, puis undo : le premier fichier revient dans le slot.
    rig.session.perform ("remplacer", [&] (model::Project& p) { p.setFlexSample (0, utf8FromPath (snare)); });
    REQUIRE (rig.samples.waitUntilIdle());
    CHECK (rig.samples.acquireSlots()->flexSample (0)->numFrames() == 800);

    rig.session.undo();
    REQUIRE (rig.samples.waitUntilIdle());
    CHECK (rig.samples.acquireSlots()->flexSample (0)->numFrames() == 1200);

    // Slot vidé : déchargé.
    rig.session.perform ("vider", [] (model::Project& p) { p.setFlexSample (0, {}); });
    REQUIRE (rig.samples.waitUntilIdle());
    CHECK (rig.samples.acquireSlots()->flexSample (0) == nullptr);
    CHECK (rig.samples.status (sample::SlotKind::Flex, 0).state == sample::SlotState::Empty);
}

TEST_CASE ("Missing sample files are reported, not fatal", "[core][session][samples]")
{
    Rig rig;
    rig.session.perform ("charger", [] (model::Project& p) { p.setFlexSample (2, "Z:/introuvable/absent.wav"); });
    REQUIRE (rig.samples.waitUntilIdle());

    const auto status = rig.samples.status (sample::SlotKind::Flex, 2);
    CHECK (status.state == sample::SlotState::Failed);
    CHECK_FALSE (status.error.empty());
}

TEST_CASE ("Session state round trips with its sample list", "[core][session][state]")
{
    const test::TempDir dir ("session_state");
    const auto kick = writeSound (dir, "kick.wav", 500);

    Rig source;
    source.session.perform ("edition", [&] (model::Project& p)
    {
        toggleTrig (p, {}, 3, 7);
        assignFlexSample (p, {}, 3, utf8FromPath (kick));
        p.setTempo (97.0);
    });

    const auto bytes = source.session.save();

    Rig target;
    target.session.perform ("avant", [] (model::Project& p) { toggleTrig (p, {}, 0, 0); });
    CHECK (target.session.load (bytes) == model::LoadError::None);
    CHECK (target.session.current() == source.session.current());
    CHECK_FALSE (target.session.getHistory().canUndo()); // nouvel état : historique vidé
    CHECK (target.audioProject() == source.session.current());

    REQUIRE (target.samples.waitUntilIdle());
    CHECK (target.samples.acquireSlots()->flexSample (0) != nullptr);

    // Données illisibles : le projet courant reste.
    const std::vector<std::uint8_t> junk { 1, 2, 3, 4, 5 };
    CHECK (target.session.load (junk) == model::LoadError::NotAProject);
    CHECK (target.session.current() == source.session.current());
}
