#include <catch2/catch_test_macros.hpp>

#include <decatrack/core/model/OctaMode.h>
#include <decatrack/core/model/ProjectSerializer.h>
#include <decatrack/core/session/BankEditing.h>
#include <decatrack/core/session/OctaCompliance.h>
#include <decatrack/core/session/PresetTransfer.h>
#include <decatrack/core/session/SlotEditing.h>


using namespace decatrack;
using model::MachineType;

namespace
{
    constexpr int kFirstMidi = model::kOctaAudioTracks; // T9
    constexpr session::PatternRef kRef { 0, 0 };

    MachineType machineOf (const model::Project& project, int track, int part = 0, int bank = 0)
    {
        return project.part (bank, part).track (track).machine;
    }

    model::Project octaProject()
    {
        model::Project project;
        model::setOctaMode (project, true);
        return project;
    }
}

TEST_CASE ("OctaMode is off by default and writes nothing", "[octa]")
{
    const model::Project blank;
    CHECK_FALSE (blank.octatrack);
    CHECK (blank.allowsMachine (0, MachineType::Midi));
    CHECK (blank.allowsMachine (kFirstMidi, MachineType::Flex));
    CHECK_FALSE (blank.hasMaster());

    auto toggled = blank;
    model::setOctaMode (toggled, true);
    const auto bytes = model::saveProject (toggled);
    model::setOctaMode (toggled, false);
    CHECK (toggled == blank);
    CHECK (model::saveProject (toggled) == model::saveProject (blank));

    // En mode, un projet vide ne coûte qu'un chunk de plus : les parts par défaut ne s'écrivent pas.
    CHECK (bytes.size() == model::saveProject (blank).size() + 9);
}

TEST_CASE ("OctaMode puts blank tracks on the MIDI machine and T8 as master", "[octa]")
{
    const auto project = octaProject();

    for (const int bank : { 0, model::kNumBanks - 1 })
        for (int part = 0; part < model::kPartsPerBank; ++part)
            for (int t = 0; t < kNumTracks; ++t)
                CHECK (machineOf (project, t, part, bank) == (t < kFirstMidi ? MachineType::Flex : MachineType::Midi));

    CHECK (project.hasMaster());
    CHECK (project.masterTrackIndex() == model::kOctaMasterTrack);
    CHECK (project.isMaster (model::kOctaMasterTrack));
    CHECK_FALSE (project.isMaster (model::kMasterTrack));
    CHECK (session::octaViolations (project).empty());
}

TEST_CASE ("OctaMode leaves set or played tracks alone and lists them", "[octa]")
{
    model::Project project;
    project.editPart (0, 0).track (2).machine = MachineType::Midi;              // T3
    project.editPart (0, 1).track (4).machine = MachineType::Midi;              // T5
    project.editPart (1, 0).track (kFirstMidi).machine = MachineType::Thru;     // B, T9
    project.editPattern (0, 0).step (10, 0).trig = model::TrigType::Sample;     // T11 : des trigs
    project.editPart (2, 0).track (12).setParam (model::ParamId::Volume, 0.5f); // T13 : réglée
    project.editPart (3, 0).scene (1).set (13, model::ParamId::Pan, 1.0f);      // T14 : une scène

    model::setOctaMode (project, true);

    CHECK (machineOf (project, 2) == MachineType::Midi);
    CHECK (machineOf (project, 10) == MachineType::Flex);
    CHECK (machineOf (project, 11) == MachineType::Midi);

    using V = session::OctaViolation;
    const std::vector<V> expected { V { 0, 0, 2, MachineType::Midi },  V { 0, 0, 10, MachineType::Flex },
                                    V { 0, 1, 4, MachineType::Midi },  V { 1, 0, 8, MachineType::Thru },
                                    V { 2, 0, 12, MachineType::Flex }, V { 3, 0, 13, MachineType::Flex } };
    CHECK (session::octaViolations (project) == expected);

    // Le trig de T11 n'est dans aucune autre bank : là, la piste suit le mode.
    CHECK (machineOf (project, 10, 0, 1) == MachineType::Midi);

    // Désactivation : les pistes vierges redeviennent FLEX, celles qui ont des trigs en mode restent.
    project.editPattern (0, 0).step (15, 0).trig = model::TrigType::Sample; // trig MIDI sur T16
    model::setOctaMode (project, false);
    CHECK (machineOf (project, 11) == MachineType::Flex);
    CHECK (machineOf (project, 15) == MachineType::Midi);
    CHECK (machineOf (project, 2) == MachineType::Midi);
    CHECK (session::octaViolations (project).empty());
}

TEST_CASE ("OctaMode survives the project file", "[octa][files]")
{
    model::Project project;
    project.editPattern (0, 0).step (kFirstMidi, 0).trig = model::TrigType::Sample; // T9 FLEX vierge : non conforme
    model::setOctaMode (project, true);
    project.editPattern (0, 0).step (10, 4).trig = model::TrigType::Sample; // T11 MIDI avec des trigs
    project.editPart (1, 2).track (0).setParam (model::ParamId::Volume, 0.25f);
    project.editPart (0, 0).track (1).sampleSlot = 3;
    session::savePart (project, 0, 0);
    session::savePart (project, 4, 1); // copie entièrement par défaut

    const auto loaded = model::loadProject (model::saveProject (project));
    REQUIRE (loaded.ok());
    CHECK (loaded.project == project);
    CHECK (loaded.project.octatrack);
    CHECK (machineOf (loaded.project, kFirstMidi) == MachineType::Flex);
    CHECK (machineOf (loaded.project, 10) == MachineType::Midi);
    CHECK (session::octaViolations (loaded.project).size() == 1);
}

TEST_CASE ("OctaMode locks the machine choice", "[octa]")
{
    auto project = octaProject();
    using Change = session::MachineChange;

    CHECK (session::setTrackMachine (project, kRef, 0, MachineType::Midi) == Change::Locked);
    CHECK (session::setTrackMachine (project, kRef, model::kOctaMasterTrack, MachineType::Midi) == Change::Locked);
    CHECK (session::setTrackMachine (project, kRef, 0, MachineType::Thru) == Change::Changed);

    for (const auto machine : { MachineType::Flex, MachineType::Static, MachineType::Thru, MachineType::Neighbor,
                                MachineType::Pickup })
        CHECK (session::setTrackMachine (project, kRef, kFirstMidi, machine) == Change::Locked);

    CHECK (session::setTrackMachine (project, kRef, kFirstMidi, MachineType::Midi) == Change::Unchanged);
    CHECK (machineOf (project, 0) == MachineType::Thru);
    CHECK (machineOf (project, kFirstMidi) == MachineType::Midi);

    // Une piste non conforme peut revenir à une machine permise.
    project.editPart (0, 0).track (15).machine = MachineType::Pickup;
    CHECK (session::setTrackMachine (project, kRef, 15, MachineType::Midi) == Change::Changed);

    // Sans le mode, tout est permis.
    model::setOctaMode (project, false);
    CHECK (session::setTrackMachine (project, kRef, 0, MachineType::Midi) == Change::Changed);

    CHECK (std::string (session::lockedMessage (7)) == "T1-T8 ARE AUDIO TRACKS : MIDI IS LOCKED");
    CHECK (std::string (session::lockedMessage (8)) == "T9-T16 ARE MIDI TRACKS : AUDIO MACHINES ARE LOCKED");
}

TEST_CASE ("OctaMode MACH encoder skips locked machines", "[octa]")
{
    auto project = octaProject();
    const auto reach = [&project] (int track, MachineType current, MachineType wanted)
    { return session::reachableMachine (project, track, current, wanted); };

    // Piste MIDI restee en Static : le premier cran vers le haut donne MIDI.
    CHECK (reach (15, MachineType::Static, MachineType::Thru) == MachineType::Midi);
    CHECK (reach (15, MachineType::Static, MachineType::Flex) == MachineType::Static);
    CHECK (reach (15, MachineType::Midi, MachineType::Pickup) == MachineType::Midi);

    // Piste audio : l'encodeur s'arrete a la derniere machine audio.
    CHECK (reach (0, MachineType::Flex, MachineType::Midi) == MachineType::Pickup);
    CHECK (reach (0, MachineType::Pickup, MachineType::Midi) == MachineType::Pickup);
    CHECK (reach (0, MachineType::Midi, MachineType::Pickup) == MachineType::Pickup);

    model::setOctaMode (project, false);
    CHECK (reach (15, MachineType::Static, MachineType::Thru) == MachineType::Thru);
}

TEST_CASE ("OctaMode refuses a sample on a MIDI track", "[octa]")
{
    auto project = octaProject();
    const auto before = project;

    CHECK (session::assignSample (project, kRef, kFirstMidi, "kick.wav") == -1);
    CHECK (session::assignFlexSample (project, kRef, 15, "kick.wav") == -1);
    CHECK (project == before);
    CHECK (session::assignSample (project, kRef, 0, "kick.wav") == 0);
}

TEST_CASE ("OctaMode refuses presets and kits that break the layout", "[octa]")
{
    auto project = octaProject();

    model::Preset midi;
    midi.sound.machine = MachineType::Midi;
    CHECK_FALSE (session::applyPreset (project, kRef, 0, midi));
    CHECK (machineOf (project, 0) == MachineType::Flex);
    CHECK (session::applyPreset (project, kRef, kFirstMidi, midi));

    model::Preset flex;
    flex.sample.file = "snare.wav";
    CHECK_FALSE (session::applyPreset (project, kRef, kFirstMidi, flex));
    CHECK (machineOf (project, kFirstMidi) == MachineType::Midi);

    // Un kit fait hors du mode : ses pistes vierges suivent le mode.
    model::Kit kit;
    kit.samples[0].file = "kick.wav";
    CHECK (session::blockedTrack (project, 0, 0, session::kitContent (project, kit)) == -1);
    CHECK (session::applyKit (project, 0, 0, kit));
    CHECK (project.part (0, 0).track (0).sampleSlot >= 0);
    CHECK (machineOf (project, kFirstMidi) == MachineType::Midi);

    // Un sample sur T9 : tout le kit est refusé, sans rien charger.
    kit.samples[kFirstMidi].file = "hat.wav";
    const auto before = project;
    CHECK (session::blockedTrack (project, 0, 0, session::kitContent (project, kit)) == kFirstMidi);
    CHECK_FALSE (session::applyKit (project, 0, 0, kit));
    CHECK (session::loadKitToEmptyPatterns (project, kit) == 0);
    CHECK (project == before);

    // Un kit du mode se charge dans les patterns vides.
    kit.samples[kFirstMidi].file.clear();
    auto empty = octaProject();
    CHECK (session::loadKitToEmptyPatterns (empty, kit) > 0);
    CHECK (session::octaViolations (empty).empty());

    // Le kit d'avant le mode est bien reconnu comme utilisé, ses pistes vierges ayant suivi le mode.
    empty.editPattern (0, 0).step (0, 0).trig = model::TrigType::Sample;
    CHECK (session::kitUsed (empty, kit));
}

TEST_CASE ("OctaMode refuses paste and reload that break the layout", "[octa]")
{
    session::Clipboard clipboard;
    {
        model::Project other;
        other.editPart (0, 0).track (2).machine = MachineType::Midi;
        session::copyPart (other, 0, 0, clipboard);
        session::copyPattern (other, kRef, clipboard);
    }

    auto project = octaProject();
    const auto before = project;
    CHECK (session::blockedTrack (project, 0, 1, *clipboard.part) == 2);
    CHECK_FALSE (session::pastePart (project, 0, 1, clipboard));
    CHECK_FALSE (session::pastePattern (project, { 1, 0 }, clipboard));
    CHECK (project == before);

    // Une part d'un projet sans le mode, aux pistes T9 à T16 vierges, se colle : elles suivent le mode.
    model::Project other;
    other.editPart (0, 0).track (0).setParam (model::ParamId::Volume, 0.5f);
    session::copyPart (other, 0, 0, clipboard);
    CHECK (session::pastePart (project, 0, 1, clipboard));
    CHECK (machineOf (project, kFirstMidi, 1) == MachineType::Midi);
    CHECK (session::octaViolations (project).empty());

    // Vider une part garde la répartition.
    CHECK (session::clearPart (project, 0, 1));
    CHECK (machineOf (project, kFirstMidi, 1) == MachineType::Midi);
    CHECK_FALSE (session::clearPart (project, 0, 1));

    // RELOAD : une copie mémorisée avec une machine non permise n'est pas remise.
    project.editPart (0, 2).track (0).machine = MachineType::Midi;
    session::savePart (project, 0, 2);
    project.editPart (0, 2).track (0).machine = MachineType::Flex;
    CHECK_FALSE (session::reloadPart (project, 0, 2));
    CHECK (machineOf (project, 0, 2) == MachineType::Flex);
}
