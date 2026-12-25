#include <catch2/catch_test_macros.hpp>

#include "AudioFileBuilder.h"

#include <decatrack/core/model/ProjectFile.h>
#include <decatrack/core/session/BankEditing.h>
#include <decatrack/core/session/PatternEditing.h>
#include <decatrack/core/session/ProjectSession.h>
#include <decatrack/core/session/SampleRelink.h>

#include <filesystem>
#include <string>

// Projets en fichier et recall (module 2.12).
using namespace decatrack;
using namespace decatrack::session;

namespace
{
    namespace fs = std::filesystem;

    fs::path writeSound (const fs::path& folder, const std::string& name, std::int64_t frames)
    {
        fs::create_directories (folder);
        const auto path = folder / name;
        const auto bytes = test::buildAudioFile (test::makeTestSignal (1, frames),
                                                 { test::Container::Wav, 16, false, "", 48000.0 });
        REQUIRE (model::writeFileAtomically (path, bytes));
        return path;
    }

    sample::SampleManagerConfig manualConfig()
    {
        sample::SampleManagerConfig config;
        config.cache = std::make_shared<sample::SampleCache>();
        config.startThreads = false;
        return config;
    }

    struct Rig
    {
        rt::SnapshotExchange<model::Project> exchange;
        sample::SampleManager samples { manualConfig() };
        ProjectSession session { exchange, samples };

        void assign (int track, const fs::path& file)
        {
            session.perform ("sample", [&] (model::Project& p) { assignFlexSample (p, {}, track, utf8FromPath (file)); });
        }

        sample::SlotStatus flex (int slot)
        {
            REQUIRE (samples.waitUntilIdle());
            return samples.status (sample::SlotKind::Flex, slot);
        }
    };

    // Un peu de tout : ce que le recall doit retrouver.
    void fillProject (model::Project& p, const std::string& file)
    {
        p.name = "Morceau";
        p.setTempo (133.0);
        p.setMasterLevel (-4.5f);
        p.setTrackMidiChannel (2, 12);

        auto mix = p.trackMix (1);
        mix.levelDb = -7.0f;
        mix.mute = true;
        p.setTrackMix (1, mix);

        p.setFlexSample (3, file);
        p.setSampleSetup (model::MachineType::Flex, 3, model::makeSampleSetup (8, 120.0f));

        auto& pattern = p.editPattern (1, 5);
        pattern.setLength (32);
        pattern.setPartIndex (2);
        pattern.tracks[0].steps[4].trig = model::TrigType::Sample;
        pattern.tracks[0].steps[4].setLock (model::ParamId::Pitch, 5.0f);

        auto& sound = p.editPart (1, 2).track (0);
        sound.sampleSlot = 3;
        sound.setParam (model::ParamId::Pitch, -3.0f);

        savePart (p, 1, 2);
        p.editPart (1, 2).track (0).setParam (model::ParamId::Pitch, -12.0f);
        savePart (p, 0, 1); // copie d'une part vierge : elle compte aussi

        p.setSelection ({ 21, { 21, 0, 21 } });
    }
}

TEST_CASE ("Project state restores everything for the host", "[core][project][recall]")
{
    const test::TempDir dir ("state_recall");
    const auto file = writeSound (dir.path(), "kick.wav", 600);

    model::Project project;
    fillProject (project, utf8FromPath (file));

    const auto state = model::decodeState (model::encodeState (project, { {}, true }));
    REQUIRE (state.result.ok());
    CHECK (state.result.project == project);
    CHECK (state.link.file.empty());
    CHECK (state.link.unsaved);

    // Sans fichier ni rien d'enregistré, les octets sont ceux du format de base.
    CHECK (model::encodeState (project, { {}, true }) == model::saveProject (project));

    // Le fichier relié et l'absence de modification sont rappelés.
    const auto link = model::ProjectLink { utf8FromPath (dir.path() / "Morceau.dtpj"), false };
    const auto linked = model::decodeState (model::encodeState (project, link));
    REQUIRE (linked.result.ok());
    CHECK (linked.result.project == project);
    CHECK (linked.link.file == link.file);
    CHECK_FALSE (linked.link.unsaved);
}

TEST_CASE ("Project files are saved, renamed and reopened", "[core][project][session]")
{
    const test::TempDir dir ("project_files");
    const auto kick = writeSound (dir.path() / "Sons", "kick.wav", 900);
    const auto path = dir.path() / "Live.dtpj";

    Rig rig;
    CHECK_FALSE (rig.session.modified());
    rig.assign (0, kick);
    rig.session.perform ("trig", [] (model::Project& p) { toggleTrig (p, {}, 0, 2); });
    CHECK (rig.session.modified());

    REQUIRE (rig.session.saveFile (path));
    CHECK_FALSE (rig.session.modified());
    CHECK (rig.session.current().name == "Live");
    CHECK (rig.session.projectFile() == utf8FromPath (path));
    CHECK_FALSE (fs::exists (dir.path() / "Live.dtpj.tmp"));

    // Le pattern choisi ne compte pas comme modification ; une chaîne, si.
    rig.session.select ({ 1, {} });
    CHECK_FALSE (rig.session.modified());
    rig.session.select ({ 0, { 0, 1 } });
    CHECK (rig.session.modified());
    rig.session.select ({});

    // Undo ramène au contenu enregistré, sans toucher au nom.
    rig.session.perform ("tempo", [] (model::Project& p) { p.setTempo (90.0); });
    CHECK (rig.session.modified());
    rig.session.undo();
    CHECK_FALSE (rig.session.modified());
    CHECK (rig.session.current().name == "Live");

    REQUIRE (rig.session.saveFile (path)); // remplace le fichier existant

    Rig other;
    REQUIRE (other.session.openFile (path) == model::LoadError::None);
    CHECK (other.session.current() == rig.session.current());
    CHECK_FALSE (other.session.modified());
    CHECK_FALSE (other.session.getHistory().canUndo());
    CHECK (other.flex (0).state == sample::SlotState::Ready);

    // L'état de l'hôte garde le fichier et les modifications en cours.
    other.session.perform ("tempo", [] (model::Project& p) { p.setTempo (99.0); });
    Rig host;
    REQUIRE (host.session.load (other.session.save()) == model::LoadError::None);
    CHECK (host.session.current() == other.session.current());
    CHECK (host.session.projectFile() == utf8FromPath (path));
    CHECK (host.session.modified());

    host.session.reset (model::Project {});
    CHECK (host.session.projectFile().empty());
    CHECK_FALSE (host.session.modified());
}

TEST_CASE ("Project files keep the current project on failure", "[core][project][session]")
{
    const test::TempDir dir ("project_errors");
    Rig rig;
    rig.session.perform ("tempo", [] (model::Project& p) { p.setTempo (77.0); });

    CHECK (rig.session.openFile (dir.path() / "absent.dtpj") == model::LoadError::Unreadable);
    CHECK (rig.session.openFile (dir.write ("texte.dtpj", { 'a', 'b', 'c', 'd', 'e' })) == model::LoadError::NotAProject);
    CHECK (rig.session.current().tempo == 77.0);
    CHECK (rig.session.projectFile().empty());

    CHECK_FALSE (rig.session.saveFile (dir.path() / "pas" / "de" / "dossier.dtpj"));
    CHECK (rig.session.projectFile().empty());
    CHECK (rig.session.current().name.empty());
    CHECK (rig.session.modified());
}

TEST_CASE ("Project folder can move with its samples", "[core][project][samples]")
{
    const test::TempDir dir ("project_moved");
    const auto before = dir.path() / "avant";
    const auto kick = writeSound (before / "Sons", "kick.wav", 700);
    const auto outside = writeSound (dir.path() / "ailleurs", "snare.wav", 300);

    Rig rig;
    rig.assign (0, kick);
    rig.assign (1, outside);
    rig.session.perform ("slices", [] (model::Project& p)
    { p.setSampleSetup (model::MachineType::Flex, 0, model::makeSampleSetup (4, 100.0f)); });
    REQUIRE (rig.session.saveFile (before / "Set.dtpj"));
    const auto state = rig.session.save();

    // Copie du dossier : la copie utilise ses propres samples.
    fs::copy (before, dir.path() / "copie", fs::copy_options::recursive);
    Rig copy;
    REQUIRE (copy.session.openFile (dir.path() / "copie" / "Set.dtpj") == model::LoadError::None);
    CHECK (copy.session.current().flexSample (0) == utf8FromPath (dir.path() / "copie" / "Sons" / "kick.wav"));
    CHECK (copy.session.current().flexSample (1) == utf8FromPath (outside));
    CHECK (copy.session.current().sampleSetup (model::MachineType::Flex, 0) == model::makeSampleSetup (4, 100.0f));
    CHECK (copy.flex (0).state == sample::SlotState::Ready);

    // Dossier déplacé : les samples rangés dedans sont retrouvés, réglages compris.
    fs::rename (before, dir.path() / "apres");
    Rig moved;
    REQUIRE (moved.session.openFile (dir.path() / "apres" / "Set.dtpj") == model::LoadError::None);
    CHECK (moved.flex (0).state == sample::SlotState::Ready);
    CHECK (moved.flex (0).numFrames == 700);
    CHECK (missingSamples (moved.session.current()).empty());

    // L'état gardé par l'hôte pointe encore l'ancien dossier : le sample est signalé, pas perdu.
    Rig host;
    REQUIRE (host.session.load (state) == model::LoadError::None);
    const auto missing = missingSamples (host.session.current());
    REQUIRE (missing.size() == 1);
    CHECK (missing[0].file == utf8FromPath (kick));
    CHECK (host.flex (0).state == sample::SlotState::Failed);
    CHECK (host.flex (1).state == sample::SlotState::Ready);
}

TEST_CASE ("Missing samples are relinked from a folder", "[core][project][samples]")
{
    const test::TempDir dir ("project_relink");
    const auto kick = writeSound (dir.path() / "kits" / "A", "kick.wav", 500);

    Rig rig;
    rig.assign (0, kick);
    rig.session.perform ("slices", [] (model::Project& p)
    { p.setSampleSetup (model::MachineType::Flex, 0, model::makeSampleSetup (2, 90.0f)); });
    CHECK (rig.flex (0).state == sample::SlotState::Ready);
    const auto state = rig.session.save();

    // Deux fichiers du même nom : celui dont les dossiers ressemblent à l'origine gagne.
    writeSound (dir.path() / "nouveau" / "B", "kick.wav", 111);
    writeSound (dir.path() / "nouveau" / "A", "KICK.wav", 222);
    fs::remove_all (dir.path() / "kits");

    Rig host;
    REQUIRE (host.session.load (state) == model::LoadError::None);
    CHECK (host.flex (0).state == sample::SlotState::Failed);

    int count = 0;
    host.session.perform ("relier", [&] (model::Project& p) { count = relinkSamples (p, dir.path() / "nouveau"); });
    CHECK (count == 1);
    CHECK (host.flex (0).numFrames == 222);
    CHECK (host.session.current().sampleSetup (model::MachineType::Flex, 0) == model::makeSampleSetup (2, 90.0f));
    CHECK (missingSamples (host.session.current()).empty());

    // Rien trouvé : le chemin d'origine reste.
    Rig empty;
    REQUIRE (empty.session.load (state) == model::LoadError::None);
    fs::create_directories (dir.path() / "vide");
    CHECK_FALSE (empty.session.perform ("relier", [&] (model::Project& p) { relinkSamples (p, dir.path() / "vide"); }));
    CHECK (empty.session.current().flexSample (0) == utf8FromPath (kick));

    // Le fichier revient à sa place : on le redemande.
    CHECK (empty.flex (0).state == sample::SlotState::Failed);
    writeSound (dir.path() / "kits" / "A", "kick.wav", 500);
    CHECK (empty.session.retryFailedSamples() == 1);
    CHECK (empty.flex (0).state == sample::SlotState::Ready);
}

TEST_CASE ("Les dossiers de samples sont enregistres avec le projet", "[core][project][files]")
{
    model::Project project;
    project.sampleFolders = { "N:\\Drums\\E-lab\\Nujazz Funk", "D:\\Sons \xc3\xa9t\xc3\xa9" };

    const auto reloaded = model::loadProject (model::saveProject (project));
    REQUIRE (reloaded.ok());
    CHECK (reloaded.project.sampleFolders == project.sampleFolders);
    CHECK (reloaded.project == project);
}
