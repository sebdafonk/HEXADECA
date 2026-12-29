#include "SetExportSupport.h"

#include <decatrack/core/external/SetExport.h>
#include <decatrack/core/external/SetImport.h>
#include <decatrack/core/mod/Lfo.h>
#include <decatrack/core/model/OctaMode.h>
#include <decatrack/core/sample/AudioFileFormat.h>
#include <decatrack/core/sample/ByteSource.h>
#include <decatrack/core/session/PatternEditing.h>
#include <decatrack/core/session/SampleSettingsFile.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using namespace decatrack;
using Catch::Approx;
using model::ParamId;
using namespace decatrack::test;

namespace fs = std::filesystem;

TEST_CASE ("Set export: MIDI tracks, mutes and channels")
{
    Source source;
    auto& project = source.project;

    auto& sound = project.editPart (0, 0).track (10); // troisième piste MIDI, canal 11
    sound.setParam (ParamId::MidiNote, 48.0f);
    sound.setParam (ParamId::MidiNote2, 7.0f);
    sound.setParam (ParamId::ArpLength, 12.0f);
    sound.setParam (model::arpStepParam (1), -4.0f);
    sound.setParam (model::midiCtrlParam (3), 90.0f); // CC2 en marche
    project.editPart (0, 0).track (11).setParam (ParamId::MidiChannel, 17.0f); // OFF

    auto mix = project.trackMix (9);
    mix.mute = true;
    project.setTrackMix (9, mix);

    auto& step = project.editPattern (0, 0).step (10, 4);
    step.trig = model::TrigType::Sample;
    step.setLock (ParamId::MidiNote, 72.0f);

    const auto result = source.run();
    REQUIRE (result.ok());
    CHECK (result.report.midiTrigs == 1);

    const auto bank = readAll (result.projectFolder / "bank01.work");
    const std::size_t pattern = external::kHeaderBytes;
    const std::size_t midiTrack = pattern + external::kPatternHeaderBytes + 8 * external::kSetTrackBytes + 2 * external::kSetMidiTrackBytes;
    CHECK (bank[midiTrack + external::kTrigMask + 7] == 0x10); // pas 5
    CHECK (bank[midiTrack + external::kMidiLockTable + 4 * 32] == 72);

    const std::size_t part = external::kHeaderBytes + 16 * (external::kSettingsOffset + external::kSettingsBytes130);
    const auto* params = bank.data() + part + external::kMidiParams + 2 * external::kMidiParamsStride;
    CHECK (params[0] == 48);
    CHECK (params[3] == 71);
    CHECK (params[21] == 90);
    CHECK (params[30] == 0x08);
    const auto* setup = bank.data() + part + external::kMidiSetups + 2 * external::kMidiSetupsStride;
    CHECK (setup[0] == 10);
    CHECK (setup[14] == 11);
    CHECK (bank[part + external::kMidiSetups + 3 * external::kMidiSetupsStride] == 16);
    CHECK (bank[part + external::kMidiArpOffsets + 2 * 16 + 1] == 0xfc);

    const auto text = readAll (result.projectFolder / "project.work");
    const std::string s (text.begin(), text.end());
    CHECK (s.find ("MIDI_TRACK_MUTE_MASK=2\r\n") != std::string::npos);
    CHECK (s.find ("MASTER_TRACK=1\r\n") != std::string::npos);
    CHECK (s.find ("VERSION=17\r\n") != std::string::npos);
    CHECK (s.find ("PATH=../AUDIO/loop.wav\r\n") != std::string::npos);
    CHECK (s.find ("PATH=../AUDIO/h\xe9.wav\r\n") != std::string::npos);
}

TEST_CASE ("Set export: a tempo per pattern writes the OS 1.40 format")
{
    Source source;
    source.project.patternTempo = true;
    auto& pattern = source.project.editPattern (0, 0);
    pattern.setTempo (90.0);
    pattern.step (0, 0).trig = model::TrigType::Sample;

    const auto result = source.run();
    REQUIRE (result.ok());
    CHECK (result.report.os140);
    CHECK (readAll (result.projectFolder / "bank01.work").size() == 636113);
    CHECK (checksumHolds (readAll (result.projectFolder / "bank01.work")));

    const auto imported = reimport (result);
    REQUIRE (imported.ok());
    CHECK (imported.project.patternTempo);
    CHECK (imported.project.pattern (0, 0).tempo == Approx (90.0));
}

TEST_CASE ("Set export: what the machine cannot do is reported")
{
    Source source;
    auto& sound = source.project.editPart (0, 0).track (0);
    sound.sampleSlot = 0;
    sound.setParam (ParamId::Sustain, 0.5f);
    sound.setParam (ParamId::FilterType, 1.0f);
    sound.setParam (ParamId::FilterFreq, 500.0f);
    sound.setParam (ParamId::Fx1Type, 3.0f); // chorus
    sound.setParam (ParamId::Fx2Type, 1.0f); // delay : trois effets pour deux places
    sound.setParam (model::lfoParam (0, model::LfoField::Dest), static_cast<float> (mod::LfoDest::Fx1A));
    sound.setParam (model::lfoParam (0, model::LfoField::Depth), 0.5f);
    source.project.editPattern (0, 0).step (0, 0).trig = model::TrigType::Sample;

    auto mix = source.project.trackMix (0);
    mix.routing = model::TrackRouting::Separate;
    source.project.setTrackMix (0, mix);

    const auto result = source.run();
    REQUIRE (result.ok());
    const auto& left = result.report.left;
    CHECK (left.count ("separate track outputs") == 1);
    CHECK (left.count ("envelope decay and sustain (not on the machine)") == 1);
    CHECK (left.count ("FX1 effect: the machine has two effects per track") == 1);
    CHECK (left.count ("LFO with a destination the machine does not have") == 1);
    CHECK_FALSE (result.report.text().empty());
}

TEST_CASE ("Set export: repeater delay, filter lock and loop setting survive the round trip")
{
    Source source;
    auto& part = source.project.editPart (0, 0);
    auto& sound = part.track (0);
    sound.sampleSlot = 0;
    sound.setParam (ParamId::Slice, 1.0f);
    sound.setParam (ParamId::FilterType, 1.0f);
    sound.setParam (ParamId::FilterFreq, 3000.0f);
    sound.setParam (ParamId::Fx2Type, 1.0f);
    sound.setParam (model::fxKnobParam (1, 1), 0.0f); // FB
    sound.setParam (model::fxKnobParam (1, 5), 0.0f); // MIX : un repeteur

    auto& pattern = source.project.editPattern (0, 0);
    pattern.step (0, 0).trig = model::TrigType::Sample;
    pattern.step (0, 4).trig = model::TrigType::Lock;
    pattern.step (0, 4).setLock (ParamId::FilterFreq, 3000.0f); // vaut le reglage de la piste
    pattern.step (0, 8).trig = model::TrigType::Sample;
    pattern.step (0, 8).setLock (ParamId::Freeze, 1.0f);

    const auto result = source.run();
    REQUIRE (result.ok());
    CHECK (result.report.left.count ("FREEZE of a delay (only a repeater can freeze)") == 0);

    const auto imported = reimport (result);
    REQUIRE (imported.ok());
    const auto& back = imported.project.part (0, 0).track (0);
    CHECK (back.param (ParamId::Fx2Type) == Approx (1.0f));
    CHECK (back.param (model::fxKnobParam (1, 5)) == Approx (0.0f));
    CHECK (back.param (ParamId::Loop) == Approx (0.0f));

    const auto& steps = imported.project.pattern (0, 0);
    CHECK (steps.step (0, 0).findLock (ParamId::Loop) == nullptr);
    CHECK (steps.step (0, 4).trig == model::TrigType::Lock);
    CHECK (steps.step (0, 4).findLock (ParamId::FilterFreq) != nullptr);
    CHECK (steps.step (0, 8).findLock (ParamId::Freeze) != nullptr);
}

TEST_CASE ("Set export: the progress callback can cancel")
{
    Source source;
    external::SetExportOptions options;
    options.progress = [] (const external::SetExportProgress& p) { return p.done < 3; };

    CHECK (external::exportSet (source.project, source.dir.path() / "out", options).error
           == external::SetExportError::Cancelled);
}

TEST_CASE ("Set export: folder names")
{
    CHECK (external::setFolderName ("Mon projet") == "Mon projet");
    CHECK (external::setFolderName ("\xc3\x89t\xc3\xa9 : /live/.") == "Ete  live");
    CHECK (external::setFolderName ("A very long project name") == "A very long proj");
    CHECK (external::setFolderName ("...") == "PROJECT");
}

// Gabarits comparés aux fichiers d'un projet neuf de la machine, s'ils sont là (dossier PRESETS de
// l'utilisateur, lu seulement) : DECATRACK_SET_TEMPLATE, et DECATRACK_SET_TEMPLATE_140 pour un bank
// jamais utilisé au format 1.40.
TEST_CASE ("Set export: templates match the factory files when available")
{
    const char* folder = std::getenv ("DECATRACK_SET_TEMPLATE");
    const char* bank140 = std::getenv ("DECATRACK_SET_TEMPLATE_140");

    if (folder == nullptr && bank140 == nullptr)
        SKIP ("no factory files given");

    if (folder != nullptr)
    {
        const fs::path base (folder);
        CHECK ((external::blankBank (false) == readAll (base / "bank02.work")));
        CHECK ((external::blankArrangement() == readAll (base / "arr01.work")));
        CHECK (external::blankMarkers().size() == readAll (base / "markers.work").size());
    }

    if (bank140 != nullptr)
    {
        // Les noms des parts (4 x 7 octets, avant la somme) gardent des restes après leur zéro.
        const auto ours = external::blankBank (true);
        const auto theirs = readAll (fs::path (bank140));
        REQUIRE (theirs.size() == ours.size());
        const auto names = static_cast<std::ptrdiff_t> (ours.size()) - 2 - 4 * 7;
        CHECK (std::equal (ours.begin(), ours.begin() + names, theirs.begin()));

        for (std::ptrdiff_t p = 0; p < 4; ++p)
            CHECK (std::string (reinterpret_cast<const char*> (ours.data()) + names + p * 7)
                   == std::string (reinterpret_cast<const char*> (theirs.data()) + names + p * 7));
    }
}
