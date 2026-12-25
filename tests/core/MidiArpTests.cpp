#include <catch2/catch_test_macros.hpp>

#include "MidiMachineTestSupport.h"

using namespace decatrack;
using namespace decatrack::test;
using namespace decatrack::test::mm;
using model::ParamId;

// Machine MIDI : arpegiateur.
TEST_CASE ("MIDI machine arpeggiator plays the chord in order at its speed", "[core][midi][machine]")
{
    auto project = makeProject();
    auto& s = sound (project);
    s.setParam (ParamId::MidiNote, 67.0f);
    s.setParam (ParamId::MidiNote2, -7.0f);  // 60
    s.setParam (ParamId::MidiNote3, -3.0f);  // 64
    s.setParam (ParamId::MidiLen, 4.0f);
    s.setParam (ParamId::ArpMode, static_cast<float> (model::ArpModeType::Up));
    s.setParam (ParamId::ArpSpeed, 6.0f);
    s.setParam (ParamId::ArpNoteLen, 3.0f);

    const auto on = notes (play (project), true);
    REQUIRE (on.size() == 4); // LEN 4 pas : 4 notes
    CHECK (on[0] == Msg { 0, 0x90, 60, 100 });
    CHECK (on[1] == Msg { kStep, 0x90, 64, 100 });
    CHECK (on[2] == Msg { 2 * kStep, 0x90, 67, 100 });
    CHECK (on[3] == Msg { 3 * kStep, 0x90, 60, 100 });

    const auto off = notes (play (project), false);
    REQUIRE (off.size() == 4);
    CHECK (off[0].at == kStep / 2); // NLEN 3 : une demi-double-croche
}

TEST_CASE ("MIDI machine arpeggiator modes, range, steps and scale", "[core][midi][machine]")
{
    auto project = makeProject();
    auto& s = sound (project);
    s.setParam (ParamId::MidiNote, 60.0f);
    s.setParam (ParamId::MidiNote2, 4.0f);
    s.setParam (ParamId::MidiNote3, 7.0f);
    s.setParam (ParamId::MidiLen, 8.0f);
    s.setParam (ParamId::ArpSpeed, 6.0f);
    s.setParam (ParamId::ArpMode, static_cast<float> (model::ArpModeType::Down));
    const auto pitches = [&] { std::vector<int> v; for (const auto& m : notes (play (project), true)) v.push_back (m.a); return v; };

    CHECK (pitches() == std::vector<int> { 67, 64, 60, 67, 64, 60, 67, 64 });

    s.setParam (ParamId::ArpMode, static_cast<float> (model::ArpModeType::Cycle));
    CHECK (pitches() == std::vector<int> { 60, 64, 67, 64, 60, 64, 67, 64 });

    s.setParam (ParamId::ArpMode, static_cast<float> (model::ArpModeType::Up));
    s.setParam (ParamId::ArpRange, 2.0f);
    CHECK (pitches() == std::vector<int> { 60, 64, 67, 72, 76, 79, 60, 64 });

    s.setParam (ParamId::ArpRange, 1.0f);
    s.setParam (ParamId::ArpMask, static_cast<float> (0xFFFF & ~2)); // le pas 2 est un silence
    const auto on = notes (play (project), true);
    CHECK (on.size() == 7);
    CHECK (on[1].at == 2 * kStep);

    s.setParam (ParamId::ArpMask, 65535.0f);
    s.setParam (ParamId::ArpScale, 1.0f); // MAJ, tonique C
    s.setParam (ParamId::ArpTranspose, 1.0f);
    CHECK (pitches() == std::vector<int> { 60, 65, 67, 60, 65, 67, 60, 65 }); // 61 -> 60, 65, 68 -> 67
}

TEST_CASE ("MIDI machine arpeggio is cut at LEN and shuffle is deterministic", "[core][midi][machine]")
{
    auto project = makeProject();
    auto& s = sound (project);
    s.setParam (ParamId::MidiNote2, 3.0f);
    s.setParam (ParamId::MidiNote3, 7.0f);
    s.setParam (ParamId::MidiLen, 1.0f);
    s.setParam (ParamId::ArpMode, static_cast<float> (model::ArpModeType::Shuffle));
    s.setParam (ParamId::ArpSpeed, 3.0f);

    const auto a = play (project);
    const auto b = play (project, { 100, 777 });
    CHECK (notes (a, true).size() == 2); // 1 pas = 2 notes (SPD 3), la coupe a LEN
    CHECK (a.messages == b.messages);   // independant de la taille des blocs
    CHECK (notes (a, false).size() == 2);
}
