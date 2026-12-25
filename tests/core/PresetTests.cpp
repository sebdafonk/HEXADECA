#include <catch2/catch_test_macros.hpp>

#include "AudioFileBuilder.h"

#include <decatrack/core/model/PresetFormat.h>
#include <decatrack/core/model/ProjectFile.h>
#include <decatrack/core/model/ProjectSerializer.h>
#include <decatrack/core/session/PatternEditing.h>
#include <decatrack/core/session/PresetLibrary.h>
#include <decatrack/core/session/PresetTransfer.h>
#include <decatrack/core/session/ProjectSession.h>
#include <decatrack/core/session/SlotEditing.h>

#include <filesystem>
#include <string>

// Presets (le son d'une piste), kits (une part), bibliothèque sur disque et réserve du projet.
using namespace decatrack;
using namespace decatrack::session;

namespace
{
    namespace fs = std::filesystem;

    fs::path writeSound (const test::TempDir& dir, const std::string& name, std::int64_t frames)
    {
        return dir.write (name, test::buildAudioFile (test::makeTestSignal (1, frames),
                                                      { test::Container::Wav, 16, false, "", 48000.0 }));
    }

    // Piste 2 du pattern A01 : un sample, une hauteur, des slices.
    void makeSound (model::Project& p, const std::string& file)
    {
        assignFlexSample (p, {}, 1, file);
        p.setSampleSetup (model::MachineType::Flex, p.partForPattern (0, 0).track (1).sampleSlot,
                          model::makeSampleSetup (8, 120.0f));
        p.editPart (0, 0).track (1).setParam (model::ParamId::Pitch, 7.0f);
    }
}

TEST_CASE ("Preset takes the sound of a track without its trigs", "[core][preset]")
{
    const test::TempDir dir ("preset_sound");
    const auto file = utf8FromPath (writeSound (dir, "snare.wav", 480));

    model::Project project;
    makeSound (project, file);
    toggleTrig (project, {}, 1, 4);

    auto preset = presetFromTrack (project, {}, 1);
    CHECK (preset.sample.file == file);
    CHECK (preset.sample.setup.slices == 8);
    CHECK (preset.sound.sampleSlot == -1);
    CHECK (preset.tags == 0);
    CHECK (suggestedPresetName (project, {}, 1) == "SNARE");

    REQUIRE (applyPreset (project, {}, 4, preset));
    const auto& applied = project.partForPattern (0, 0).track (4);
    CHECK (applied.param (model::ParamId::Pitch) == 7.0f);
    CHECK (applied.sampleSlot == project.partForPattern (0, 0).track (1).sampleSlot); // même contenu : même slot
    CHECK_FALSE (project.pattern (0, 0).step (4, 4).hasTrig());
}

TEST_CASE ("Preset sample never replaces a slot already in use", "[core][preset]")
{
    const test::TempDir dir ("preset_slot");
    const auto kick = utf8FromPath (writeSound (dir, "kick.wav", 480));
    const auto hat = utf8FromPath (writeSound (dir, "hat.wav", 240));

    model::Project source;
    makeSound (source, hat);
    const auto preset = presetFromTrack (source, {}, 1);

    model::Project project;
    assignFlexSample (project, {}, 0, kick);
    REQUIRE (applyPreset (project, {}, 1, preset));
    CHECK (project.flexSample (0) == kick);
    const int slot = project.partForPattern (0, 0).track (1).sampleSlot;
    CHECK (slot > 0);
    CHECK (project.flexSample (slot) == hat);
    CHECK (project.sampleSetup (model::MachineType::Flex, slot).slices == 8);
}

TEST_CASE ("Kit replaces a part and fills only blank patterns", "[core][preset]")
{
    const test::TempDir dir ("preset_kit");
    const auto file = utf8FromPath (writeSound (dir, "loop.wav", 480));

    model::Project source;
    makeSound (source, file);
    const auto kit = kitFromPart (source, 0, 0);
    CHECK (kit.samples[1].file == file);

    model::Project project;
    project.editPart (0, 2).track (0).setParam (model::ParamId::Pitch, 3.0f);
    REQUIRE (applyKit (project, 0, 2, kit));
    CHECK (project.part (0, 2).track (0).param (model::ParamId::Pitch) == 0.0f);
    CHECK (project.part (0, 2).track (1).param (model::ParamId::Pitch) == 7.0f);
    CHECK (kitFromPart (project, 0, 2).samples[1].file == file);

    model::Project written;
    toggleTrig (written, {}, 0, 0); // A01 joue la part 1 de la bank A
    const int loaded = loadKitToEmptyPatterns (written, kit);
    CHECK (loaded > 0);
    CHECK (written.part (0, 0) == model::Part {});
    CHECK (written.part (1, 0) != model::Part {});
}

TEST_CASE ("Preset library saves, lists and protects its slots", "[core][preset]")
{
    const test::TempDir dir ("preset_library");
    const auto original = writeSound (dir, "bass.wav", 480);

    model::Project project;
    makeSound (project, utf8FromPath (original));

    PresetLibrary library (dir.path() / "library");
    auto preset = presetFromTrack (project, {}, 1);
    preset.name = "DEEP";
    preset.tags = 1u << 3;

    CHECK (library.firstFree (LibraryKind::Preset, 0) == 0);
    REQUIRE (library.savePreset (0, 0, preset) == LibraryStatus::Ok);
    CHECK (library.firstFree (LibraryKind::Preset, 0) == 1);

    // Le sample est copié : le preset reste lisible quand l'original disparaît.
    fs::remove (original);
    const auto saved = library.preset (0, 0);
    REQUIRE (saved);
    CHECK (saved->name == "DEEP");
    CHECK (saved->tags == 1u << 3);
    CHECK (saved->sound == preset.sound);
    CHECK (saved->sample.setup == preset.sample.setup);
    CHECK (fs::is_regular_file (pathFromUtf8 (saved->sample.file)));
    CHECK (library.savePreset (1, 5, preset) == LibraryStatus::SampleNotCopied);

    REQUIRE (library.setProtected (LibraryKind::Preset, 0, 0, true) == LibraryStatus::Ok);
    CHECK (library.savePreset (0, 0, preset) == LibraryStatus::Protected);
    CHECK (library.rename (LibraryKind::Preset, 0, 0, "NO") == LibraryStatus::Protected);
    CHECK (library.setTags (0, 0, 0) == LibraryStatus::Protected);
    CHECK (library.remove (LibraryKind::Preset, 0, 0) == LibraryStatus::Protected);

    REQUIRE (library.copyToBank (LibraryKind::Preset, 0, 0, 2) == LibraryStatus::Ok);
    CHECK (library.list (LibraryKind::Preset, 2).size() == 1);
    CHECK_FALSE (library.list (LibraryKind::Preset, 2).front().locked);
    CHECK (library.remove (LibraryKind::Preset, 2, 0) == LibraryStatus::Ok);
    CHECK (library.remove (LibraryKind::Preset, 2, 0) == LibraryStatus::Empty);
}

TEST_CASE ("Kit library round trip", "[core][preset]")
{
    const test::TempDir dir ("preset_kit_library");
    model::Project project;
    makeSound (project, utf8FromPath (writeSound (dir, "pad.wav", 480)));

    PresetLibrary library (dir.path() / "library");
    auto kit = kitFromPart (project, 0, 0);
    kit.name = "LIVE SET";
    REQUIRE (library.saveKit (3, 10, kit) == LibraryStatus::Ok);

    const auto saved = library.kit (3, 10);
    REQUIRE (saved);
    CHECK (saved->name == "LIVE SET");
    CHECK (saved->part == kit.part);
    CHECK (saved->samples[1].setup == kit.samples[1].setup);

    const auto entries = library.list (LibraryKind::Kit, 3);
    REQUIRE (entries.size() == 1);
    CHECK (entries.front().slot == 10);
    CHECK (entries.front().tracks == 1);
}

TEST_CASE ("Preset pool is kept in the project file", "[core][preset]")
{
    const test::TempDir dir ("preset_pool");
    const auto file = utf8FromPath (writeSound (dir, "vox.wav", 480));

    model::Project project;
    const auto plain = model::saveProject (project);
    makeSound (project, file);

    auto preset = presetFromTrack (project, {}, 1);
    preset.name = "VOX";
    CHECK (addToPool (project, preset) == PoolResult::Added);
    CHECK (addToPool (project, preset) == PoolResult::AlreadyThere);
    CHECK (presetUsed (project, preset) == false); // aucun pattern écrit
    toggleTrig (project, {}, 1, 0);
    CHECK (presetUsed (project, preset));

    auto midi = preset;
    midi.sound.machine = model::MachineType::Midi;
    CHECK (addToPool (project, midi) == PoolResult::MidiRefused);

    const auto decoded = model::loadProject (model::saveProject (project));
    REQUIRE (decoded.ok());
    CHECK (*decoded.project.pool == *project.pool);

    // Sans réserve, le fichier ne grossit pas.
    CHECK (model::saveProject (model::Project {}) == plain);
}

TEST_CASE ("Audition publishes a copy and leaves the history alone", "[core][preset]")
{
    sample::SampleManagerConfig config;
    config.cache = std::make_shared<sample::SampleCache>();
    config.startThreads = false;

    rt::SnapshotExchange<model::Project> exchange;
    sample::SampleManager samples { std::move (config) };
    ProjectSession session { exchange, samples };

    auto other = session.current();
    other.editPart (0, 0).track (0).setParam (model::ParamId::Pitch, 12.0f);
    session.audition (other);
    CHECK (*exchange.acquireLatest() == other);
    CHECK_FALSE (session.getHistory().canUndo());

    session.endAudition();
    CHECK (*exchange.acquireLatest() == session.current());
}
