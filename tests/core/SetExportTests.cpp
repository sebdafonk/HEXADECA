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

TEST_CASE ("Set export: refused outside the mode and while a track is not compliant")
{
    Source source;
    const auto out = source.dir.path() / "out";

    model::setOctaMode (source.project, false);
    CHECK (source.run().error == external::SetExportError::NotOctaMode);
    CHECK_FALSE (fs::exists (out));

    model::setOctaMode (source.project, true);
    source.project.editPart (0, 1).track (0).machine = model::MachineType::Midi;
    CHECK (source.run().error == external::SetExportError::NotCompliant);
    CHECK_FALSE (fs::exists (out));

    source.project.editPart (0, 1).track (0).machine = model::MachineType::Flex;
    source.project.editPart (3, 2).track (9).machine = model::MachineType::Flex; // machine audio sur une piste MIDI
    CHECK (source.run().error == external::SetExportError::NotCompliant);
    CHECK_FALSE (fs::exists (out));
}

TEST_CASE ("Set export: 52 project files, checksums, audio pool and ot files")
{
    Source source;
    const auto result = source.run();
    REQUIRE (result.ok());
    CHECK (result.setFolder.filename() == "Mon projet");
    CHECK (result.projectFolder == result.setFolder / "Mon projet");

    std::vector<std::string> names { "project", "markers" };

    for (int i = 1; i <= 16; ++i)
        names.push_back ((i < 10 ? "bank0" : "bank") + std::to_string (i));
    for (int i = 1; i <= 8; ++i)
        names.push_back ("arr0" + std::to_string (i));

    for (const auto& name : names)
    {
        INFO (name);
        const auto work = readAll (result.projectFolder / (name + ".work"));
        REQUIRE_FALSE (work.empty());
        CHECK ((work == readAll (result.projectFolder / (name + ".strd"))));

        if (name.rfind ("bank", 0) == 0)
            CHECK (work.size() == 636049);
        else if (name == "markers")
            CHECK (work.size() == 207000);
        else if (name != "project")
            CHECK (work.size() == 11336);

        if (name != "project")
            CHECK (checksumHolds (work));
    }

    int files = 0;

    for ([[maybe_unused]] const auto& entry : fs::directory_iterator (result.projectFolder))
        ++files;

    CHECK (files == 52);

    // Le fichier 44,1 kHz est copié tel quel, l'autre converti en 44,1 kHz 24 bits.
    const auto audio = result.setFolder / "AUDIO";
    CHECK ((readAll (audio / "loop.wav") == readAll (source.dir.path() / "loop.wav")));
    CHECK (result.report.samples == 2);
    CHECK (result.report.converted == 1);

    sample::FileByteSource converted (audio / fs::path (L"h\u00e9.wav"));
    const auto info = sample::parseAudioFile (converted);
    REQUIRE (info.valid);
    CHECK (info.sampleRate == 44100.0);
    CHECK (info.bitsPerSample == 24);
    CHECK (info.numChannels == 2);
    CHECK (info.numFrames == 4410);

    model::SampleSetup read;
    const auto ot = readAll (audio / "loop.ot");
    REQUIRE (session::decodeSampleSettings (ot, 88200, read));
    CHECK (read.bpm == Approx (120.0f));
    CHECK (read.points.size() == 3);
    CHECK (read.gainDb == Approx (6.0f));

    // Un second export ne touche pas au premier.
    const auto again = source.run();
    REQUIRE (again.ok());
    CHECK (again.setFolder != result.setFolder);
}

TEST_CASE ("Set export: round trip through the import")
{
    Source source;
    auto& project = source.project;
    project.setTempo (131.0);

    auto& part = project.editPart (0, 1);
    auto& kick = part.track (0);
    kick.sampleSlot = 0;
    kick.setParam (ParamId::Pitch, -3.0f);
    kick.setParam (ParamId::Gate, 64.0f);
    kick.setParam (ParamId::Slice, 2.0f);
    kick.setParam (ParamId::Loop, 2.0f);
    kick.setParam (ParamId::FilterType, 1.0f);
    kick.setParam (ParamId::FilterFreq, 2000.0f);
    kick.setParam (ParamId::FilterReso, 0.5f);
    kick.setParam (ParamId::Fx2Type, 1.0f); // delay
    kick.setParam (model::fxKnobParam (1, 0), 5.5f / 14.0f);
    kick.setParam (model::fxKnobParam (1, 1), 0.4f);
    kick.setParam (model::fxKnobParam (1, 3), 1.0f);
    kick.setParam (model::fxKnobParam (1, 5), 0.3f);
    kick.setParam (ParamId::DelaySend, 0.5f);
    kick.setParam (model::lfoParam (0, model::LfoField::Dest), 1.0f); // hauteur
    kick.setParam (model::lfoParam (0, model::LfoField::Depth), 0.2f);
    kick.setParam (model::lfoParam (0, model::LfoField::Speed), 24.0f);

    auto& snare = part.track (1);
    snare.machine = model::MachineType::Static;
    snare.sampleSlot = 2;
    snare.setParam (ParamId::Start, 0.25f);
    snare.setParam (ParamId::Length, 0.5f);
    snare.setParam (ParamId::Rate, -1.0f);
    snare.setParam (ParamId::Pan, -0.5f);
    snare.setParam (ParamId::Attack, 100.0f);
    snare.setParam (ParamId::Release, 500.0f);
    snare.setParam (ParamId::Gate, 4.0f);

    part.sideScene = { 2, 5 };
    part.scene (2).set (0, ParamId::Pitch, 7.0f);
    part.scene (5).set (1, ParamId::Pan, 1.0f);

    auto& pattern = project.editPattern (0, 2);
    pattern.setPartIndex (1);
    pattern.setLength (32);
    pattern.setSwing (62);
    pattern.setTrackLength (1, 12);
    pattern.setTrackScale (1, static_cast<int> (model::PatternScale::Half));

    auto& first = pattern.step (0, 0);
    first.trig = model::TrigType::Sample;

    auto& locked = pattern.step (0, 5);
    locked.trig = model::TrigType::Sample;
    locked.setLock (ParamId::Pitch, 4.0f);
    locked.setLock (ParamId::Slice, 3.0f);
    locked.setLock (ParamId::FilterFreq, 5000.0f);
    locked.setLock (ParamId::Volume, 0.4f);
    locked.setLock (ParamId::TrigCount, 3.0f);
    locked.condition = model::makeCondition (static_cast<int> (model::ConditionType::Ratio), 2, 3);
    locked.setMicroTiming (-5);
    locked.slide = true;

    auto& retrig = pattern.step (0, 9);
    retrig.trig = model::TrigType::Trigless;
    retrig.condition = model::makeCondition (static_cast<int> (model::ConditionType::Fill));

    auto& lockOnly = pattern.step (0, 40);
    lockOnly.trig = model::TrigType::Lock;
    lockOnly.setLock (ParamId::Pan, 0.5f);

    auto& onStatic = pattern.step (1, 3);
    onStatic.trig = model::TrigType::Sample;
    onStatic.oneShot = true;
    onStatic.setLock (ParamId::Start, 0.75f);
    onStatic.setLock (ParamId::SampleLock, 3.0f);
    onStatic.record = true;

    const auto exported = source.run();
    REQUIRE (exported.ok());
    CHECK (exported.report.patterns == 1);
    CHECK (exported.report.trigs == 5);

    const auto imported = reimport (exported);
    REQUIRE (imported.ok());
    const auto& back = imported.project;

    CHECK (back.octatrack);
    CHECK (back.tempo == Approx (131.0));
    CHECK (back.sampleSetup (model::MachineType::Flex, 0).points.size() == 3);
    CHECK (back.sampleSetup (model::MachineType::Flex, 0).bpm == Approx (120.0f));
    CHECK (back.sampleSetup (model::MachineType::Flex, 0).gainDb == Approx (6.0f));

    const auto& p = back.part (0, 1);
    CHECK (p.track (0).machine == model::MachineType::Flex);
    CHECK (p.track (0).sampleSlot == 0);
    CHECK (p.track (0).param (ParamId::Pitch) == Approx (-3.0f));
    CHECK (p.track (0).param (ParamId::Gate) == Approx (64.0f));
    CHECK (p.track (0).param (ParamId::Slice) == Approx (2.0f));
    CHECK (p.track (0).param (ParamId::FilterType) == Approx (1.0f));
    CHECK (p.track (0).param (ParamId::FilterFreq) == Approx (2000.0f).margin (60.0));
    CHECK (p.track (0).param (ParamId::FilterReso) == Approx (0.5f).margin (0.01));
    CHECK (p.track (0).param (ParamId::Fx2Type) == Approx (1.0f));
    CHECK (p.track (0).param (model::fxKnobParam (1, 0)) == Approx (5.5f / 14.0f).margin (0.01));
    CHECK (p.track (0).param (model::fxKnobParam (1, 1)) == Approx (0.4f).margin (0.01));
    CHECK (p.track (0).param (model::fxKnobParam (1, 5)) == Approx (0.3f).margin (0.01));
    CHECK (p.track (0).param (ParamId::DelaySend) == Approx (0.5f).margin (0.01));
    CHECK (p.track (0).param (model::lfoParam (0, model::LfoField::Dest)) == Approx (1.0f));
    CHECK (p.track (0).param (model::lfoParam (0, model::LfoField::Depth)) == Approx (0.2f).margin (0.01));
    CHECK (p.track (0).param (model::lfoParam (0, model::LfoField::Speed)) == Approx (24.0f));

    CHECK (p.track (1).machine == model::MachineType::Static);
    CHECK (p.track (1).sampleSlot == 2);
    CHECK (p.track (1).param (ParamId::Start) == Approx (0.25f).margin (0.005));
    CHECK (p.track (1).param (ParamId::Length) == Approx (0.5f).margin (0.005));
    CHECK (p.track (1).param (ParamId::Rate) == Approx (-1.0f));
    CHECK (p.track (1).param (ParamId::Pan) == Approx (-0.5f).margin (0.01));
    CHECK (p.track (1).param (ParamId::Attack) == Approx (100.0f).epsilon (0.05));
    CHECK (p.track (1).param (ParamId::Release) == Approx (500.0f).epsilon (0.05));
    CHECK (p.track (1).param (ParamId::Gate) == Approx (4.0f));

    CHECK (p.sideScene[0] == 2);
    CHECK (p.sideScene[1] == 5);
    REQUIRE (p.scene (2).find (0, ParamId::Pitch) != nullptr);
    CHECK (p.scene (2).find (0, ParamId::Pitch)->value == Approx (7.0f));
    REQUIRE (p.scene (5).find (1, ParamId::Pan) != nullptr);

    const auto& q = back.pattern (0, 2);
    CHECK (q.partIndex == 1);
    CHECK (q.length == 32);
    CHECK (q.trackSwing (0) == 62);
    CHECK (q.trackLength (1) == 12);
    CHECK (q.trackScale (1) == model::PatternScale::Half);
    CHECK (q.trackLength (0) == 32);

    CHECK (q.step (0, 0).trig == model::TrigType::Sample);
    const auto& s = q.step (0, 5);
    CHECK (s.trig == model::TrigType::Sample);
    CHECK (s.slide);
    CHECK (s.microTiming == -5);
    CHECK (s.condition == locked.condition);
    const auto lockValue = [] (const model::Step& step, ParamId id)
    {
        const auto* lock = step.findLock (id);
        REQUIRE (lock != nullptr);
        return lock->value;
    };
    CHECK (lockValue (s, ParamId::Pitch) == Approx (4.0f));
    CHECK (lockValue (s, ParamId::Slice) == Approx (3.0f));
    CHECK (lockValue (s, ParamId::FilterFreq) == Approx (5000.0f).margin (150.0));
    CHECK (lockValue (s, ParamId::Volume) == Approx (0.4f).margin (0.01));
    CHECK (lockValue (s, ParamId::TrigCount) == Approx (3.0f));

    CHECK (q.step (0, 9).trig == model::TrigType::Trigless);
    CHECK (q.step (0, 9).condition == retrig.condition);
    CHECK (q.step (0, 40).trig == model::TrigType::Lock);
    CHECK (lockValue (q.step (0, 40), ParamId::Pan) == Approx (0.5f).margin (0.01));
    CHECK (q.step (1, 3).oneShot);
    CHECK (q.step (1, 3).record);
    CHECK (lockValue (q.step (1, 3), ParamId::Start) == Approx (0.75f).margin (0.005));
    CHECK (lockValue (q.step (1, 3), ParamId::SampleLock) == Approx (3.0f));
}
