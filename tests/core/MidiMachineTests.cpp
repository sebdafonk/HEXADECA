#include <catch2/catch_test_macros.hpp>

#include "MidiMachineTestSupport.h"

#include <decatrack/core/midi/MidiSettings.h>
#include <decatrack/core/model/ProjectSerializer.h>

using namespace decatrack;
using namespace decatrack::test;
using namespace decatrack::test::mm;
using model::ParamId;

// Machine MIDI : accords, controles, bank et programme (module machine-midi).

TEST_CASE ("MIDI machine sends a chord and no sound", "[core][midi][machine]")
{
    auto project = makeProject();
    sound (project).setParam (ParamId::MidiNote, 60.0f);
    sound (project).setParam (ParamId::MidiNote2, 4.0f);
    sound (project).setParam (ParamId::MidiNote3, 7.0f);
    sound (project).setParam (ParamId::MidiVel, 90.0f);
    sound (project).setParam (ParamId::MidiLen, 2.0f);

    const auto r = play (project);
    const auto on = notes (r, true);
    const auto off = notes (r, false);

    REQUIRE (on.size() == 3);
    CHECK (on[0] == Msg { 0, 0x90, 60, 90 });
    CHECK (on[1] == Msg { 0, 0x90, 64, 90 });
    CHECK (on[2] == Msg { 0, 0x90, 67, 90 });
    REQUIRE (off.size() == 3);
    CHECK (off[0].at == 2 * kStep);
    CHECK (off[0].status == 0x80);
    CHECK (*std::max_element (r.left.begin(), r.left.end()) == 0.0f);
}

TEST_CASE ("MIDI machine channel: track channel, explicit or off", "[core][midi][machine]")
{
    auto project = makeProject();
    project.setTrackMidiChannel (0, 5);
    CHECK (notes (play (project), true)[0].status == 0x94);

    sound (project).setParam (ParamId::MidiChannel, 9.0f);
    CHECK (notes (play (project), true)[0].status == 0x98);

    sound (project).setParam (ParamId::MidiChannel, 17.0f); // OFF
    CHECK (notes (play (project), true).empty());
}

TEST_CASE ("MIDI machine infinite length holds until the next trig", "[core][midi][machine]")
{
    auto project = makeProject();
    sound (project).setParam (ParamId::MidiLen, 64.0f);
    project.editPattern (0, 0).step (0, 3).trig = model::TrigType::Sample;

    const auto off = notes (play (project), false);
    REQUIRE (off.size() == 1);
    CHECK (off[0].at == 3 * kStep); // coupee par le trig suivant
}

TEST_CASE ("MIDI machine step p-locks note and velocity; velocity 0 sends no note", "[core][midi][machine]")
{
    auto project = makeProject();
    project.editPattern (0, 0).step (0, 0).setLock (ParamId::MidiNote, 72.0f);
    project.editPattern (0, 0).step (0, 2).trig = model::TrigType::Sample;
    project.editPattern (0, 0).step (0, 2).setLock (ParamId::MidiVel, 0.0f);

    const auto on = notes (play (project), true);
    REQUIRE (on.size() == 1);
    CHECK (on[0].a == 72);
}

TEST_CASE ("MIDI machine controls, p-locks and OFF", "[core][midi][machine]")
{
    auto project = makeProject();
    auto& s = sound (project);
    s.setParam (model::midiCtrlParam (2), 64.0f);  // CC1 -> controleur 16
    s.setParam (ParamId::MidiPitchBend, 100.0f);
    s.setParam (ParamId::MidiAftertouch, 20.0f);
    project.editPattern (0, 0).step (0, 4).trig = model::TrigType::Sample;
    project.editPattern (0, 0).step (0, 4).setLock (model::midiCtrlParam (2), 100.0f);

    const auto r = play (project);
    const auto cc = ofType (r, 0xB0);
    REQUIRE (cc.size() == 2);
    CHECK (cc[0] == Msg { 0, 0xB0, 16, 64 });
    CHECK (cc[1] == Msg { 4 * kStep, 0xB0, 16, 100 });
    CHECK (ofType (r, 0xE0).size() == 1);
    CHECK (ofType (r, 0xE0)[0].b == 100);
    CHECK (ofType (r, 0xD0).size() == 1);
    CHECK (ofType (r, 0xD0)[0].a == 20);

    s.setParam (ParamId::MidiCcNum1, 74.0f);
    CHECK (ofType (play (project), 0xB0)[0].a == 74);

    auto off = makeProject();
    CHECK (ofType (play (off), 0xB0).empty()); // OFF par defaut : rien n'est envoye
}

TEST_CASE ("MIDI machine sends bank and program change once per part", "[core][midi][machine]")
{
    auto project = makeProject();
    auto& s = sound (project);
    s.setParam (ParamId::MidiBank, 3.0f);
    s.setParam (ParamId::MidiSubBank, 1.0f);
    s.setParam (ParamId::MidiProgram, 12.0f);

    const auto r = play (project);
    const auto cc = ofType (r, 0xB0);
    REQUIRE (cc.size() == 2);
    CHECK (cc[0] == Msg { 0, 0xB0, 0, 3 });
    CHECK (cc[1] == Msg { 0, 0xB0, 32, 1 });
    REQUIRE (ofType (r, 0xC0).size() == 1);
    CHECK (ofType (r, 0xC0)[0].a == 12);
}

TEST_CASE ("MIDI machine LFO modulates a CC and the render does not allocate", "[core][midi][machine]")
{
    auto project = makeProject();
    auto& s = sound (project);
    s.setParam (model::midiCtrlParam (2), 64.0f);
    s.setParam (ParamId::Lfo1Dest, 3.0f); // CC1
    s.setParam (ParamId::Lfo1Depth, 0.5f);
    s.setParam (ParamId::Lfo1Speed, 16.0f);

    const auto r = play (project);
    const auto cc = ofType (r, 0xB0);
    CHECK (cc.size() > 4);
    int low = 127, high = 0;

    for (const auto& m : cc)
        low = std::min (low, m.b), high = std::max (high, m.b);

    CHECK (high - low > 10);
    CHECK (r.allocations == 0);
    CHECK (play (project, { 64, 300 }).messages == r.messages);
}

TEST_CASE ("MIDI machine settings round trip through the project file", "[core][midi][machine]")
{
    auto project = makeProject();
    sound (project).setParam (ParamId::ArpMode, 3.0f);
    sound (project).setParam (model::arpStepParam (5), 7.0f);
    sound (project).setParam (ParamId::MidiProgram, 9.0f);

    const auto result = model::loadProject (model::saveProject (project));
    REQUIRE (result.ok());
    const auto& loaded = result.project;
    const auto soundOf = [&] { return loaded.part (0, loaded.pattern (0, 0).partIndex).track (0); };
    CHECK (soundOf().machine == model::MachineType::Midi);
    CHECK (soundOf().param (ParamId::ArpMode) == 3.0f);
    CHECK (soundOf().param (model::arpStepParam (5)) == 7.0f);
    CHECK (soundOf().param (ParamId::MidiProgram) == 9.0f);
}

TEST_CASE ("Scale snapping and defaults", "[core][midi][machine]")
{
    CHECK (midi::snapToScale (61, 1, 0) == 60);
    CHECK (midi::snapToScale (64, 1, 0) == 64);
    CHECK (midi::snapToScale (61, 0, 0) == 61);
    CHECK (midi::snapToScale (62, 1, 2) == 62); // D majeur : 62 est la tonique
    CHECK (midi::snapToScale (63, 1, 2) == 62);

    const model::TrackSound defaults;
    const auto s = midi::midiSettings (defaults, model::Step {}, 3);
    CHECK (s.channel == 3);
    CHECK (s.note == 60);
    CHECK (s.velocity == 100);
    CHECK (s.mode == model::ArpModeType::Off);

    for (const int c : s.ctrl)
        CHECK (c == -1);
}
