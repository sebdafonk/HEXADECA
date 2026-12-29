#include <catch2/catch_test_macros.hpp>

#include <decatrack/core/model/OctaMode.h>
#include <decatrack/core/model/ProjectSerializer.h>
#include <decatrack/core/session/BankEditing.h>
#include <decatrack/core/session/OctaCompliance.h>

// Projet dont la piste master est la dernière piste : le mode la fait passer sur T8, puis la ramène.
using namespace decatrack;
using model::MachineType;

namespace
{
    constexpr int kT8 = model::kOctaMasterTrack;
    constexpr int kLast = model::kMasterTrack;

    // Master réglée sur la dernière piste : sons (dont la copie de SAVE Part), scène, trig et tranche.
    model::Project projectWithMaster()
    {
        model::Project project;
        project.masterTrack = true;

        auto& sound = project.editPart (0, 1).track (kLast);
        sound.machine = MachineType::Static;
        sound.setParam (model::ParamId::Volume, 0.5f);
        session::savePart (project, 0, 1);
        project.editPart (0, 1).scene (2).set (kLast, model::ParamId::Pan, 1.0f);
        project.editPattern (0, 0).step (kLast, 4).trig = model::TrigType::Lock;

        model::TrackMix mix;
        mix.setLevelDb (-6.0f);
        project.setTrackMix (kLast, mix);
        return project;
    }
}

TEST_CASE ("OctaMode moves the master from the last track to T8 and back", "[octa]")
{
    const auto original = projectWithMaster();
    auto project = original;
    model::setOctaMode (project, true);

    CHECK (project.octaMasterFromLast);
    CHECK (project.masterTrack);
    CHECK (project.isMaster (kT8));

    const auto& sound = project.part (0, 1).track (kT8);
    CHECK (sound.machine == MachineType::Static);
    CHECK (sound == original.part (0, 1).track (kLast));
    CHECK (project.part (0, 1).scene (2).usesTrack (kT8));
    CHECK_FALSE (project.part (0, 1).scene (2).usesTrack (kLast));
    CHECK (project.pattern (0, 0).tracks[kT8] == original.pattern (0, 0).tracks[kLast]);
    CHECK (project.trackMix (kT8).levelDb == -6.0f);
    CHECK (project.trackMidiChannel (kT8) == original.trackMidiChannel (kT8));
    CHECK (project.trackMidiChannel (kLast) == original.trackMidiChannel (kLast));

    // La dernière piste, vidée, est une piste MIDI comme les autres.
    CHECK (project.part (0, 1).track (kLast).machine == MachineType::Midi);
    CHECK (project.pattern (0, 0).tracks[kLast] == model::Project().pattern (0, 0).tracks[kLast]);
    CHECK (session::octaViolations (project).empty());

    model::setOctaMode (project, false);
    CHECK (project == original);
}

TEST_CASE ("OctaMode remembers the moved master in the project file", "[octa][files]")
{
    const auto original = projectWithMaster();
    auto project = original;
    model::setOctaMode (project, true);

    const auto loaded = model::loadProject (model::saveProject (project));
    REQUIRE (loaded.ok());
    CHECK (loaded.project == project);
    CHECK (loaded.project.octaMasterFromLast);

    auto restored = loaded.project;
    model::setOctaMode (restored, false);
    CHECK (restored == original);
}

TEST_CASE ("OctaMode leaves the master where it is when T8 is in use", "[octa]")
{
    auto original = projectWithMaster();
    original.editPattern (3, 0).step (kT8, 0).trig = model::TrigType::Sample;

    auto project = original;
    model::setOctaMode (project, true);

    CHECK_FALSE (project.octaMasterFromLast);
    CHECK (project.part (0, 1).track (kLast).machine == MachineType::Static);
    CHECK (session::octaViolations (project).size() == 2); // T16 réglée (part 2) et jouée (part 1)

    model::setOctaMode (project, false);
    CHECK (project == original);
}

TEST_CASE ("OctaMode moves a master set to the MIDI machine as an audio track", "[octa]")
{
    auto project = projectWithMaster();
    project.editPart (0, 1).track (kLast).machine = MachineType::Midi;
    model::setOctaMode (project, true);

    CHECK (project.part (0, 1).track (kT8).machine == MachineType::Flex);
    CHECK (project.part (0, 1).track (kT8).param (model::ParamId::Volume) == 0.5f);
    CHECK (session::octaViolations (project).empty());
}

TEST_CASE ("OctaMode does not give the master back to a track set meanwhile", "[octa]")
{
    auto project = projectWithMaster();
    model::setOctaMode (project, true);
    project.editPattern (0, 0).step (kLast, 0).trig = model::TrigType::Sample; // une piste MIDI programmée

    model::setOctaMode (project, false);

    CHECK_FALSE (project.masterTrack);
    CHECK_FALSE (project.octaMasterFromLast);
    CHECK (project.part (0, 1).track (kT8).machine == MachineType::Static);
    CHECK (project.part (0, 0).track (kLast).machine == MachineType::Midi);
    CHECK (project.pattern (0, 0).step (kLast, 0).trig == model::TrigType::Sample);
}

TEST_CASE ("OctaMode moves nothing without a master track", "[octa]")
{
    auto project = projectWithMaster();
    project.masterTrack = false;
    model::setOctaMode (project, true);

    CHECK_FALSE (project.octaMasterFromLast);
    CHECK (project.part (0, 1).track (kLast).machine == MachineType::Static);
    CHECK (project.part (0, 1).track (kT8) == model::TrackSound {});
}
