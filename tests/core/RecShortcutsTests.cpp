#include <decatrack/core/control/RecShortcuts.h>

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstdint>

using namespace decatrack::control;

TEST_CASE ("Raccourcis REC : notes jouees et relachees", "[recshortcuts]")
{
    const std::array<std::uint8_t, 3> on { 0x92, 60, 100 };
    const auto played = parseNoteEvent (on.data(), 3);
    REQUIRE (played.has_value());
    CHECK (played->note == MidiNote { 3, 60 });
    CHECK (played->on);

    const std::array<std::uint8_t, 3> zero { 0x92, 60, 0 };
    CHECK_FALSE (parseNoteEvent (zero.data(), 3)->on); // note on de velocite 0 = relachee

    const std::array<std::uint8_t, 3> off { 0x82, 60, 40 };
    CHECK_FALSE (parseNoteEvent (off.data(), 3)->on);

    const std::array<std::uint8_t, 3> cc { 0xb2, 21, 100 };
    CHECK_FALSE (parseNoteEvent (cc.data(), 3).has_value());
    CHECK_FALSE (parseNoteEvent (on.data(), 2).has_value());
    CHECK_FALSE (parseNoteEvent (nullptr, 3).has_value());
}

TEST_CASE ("Raccourcis REC : la prochaine note jouee est attribuee a la touche choisie", "[recshortcuts]")
{
    RecNoteMap map;
    CHECK_FALSE (map.receive ({ { 1, 60 }, true }).has_value()); // rien d'attribue

    map.startLearning (1);
    CHECK (map.learningTarget() == 1);

    // Un relachement n'apprend rien.
    CHECK_FALSE (map.receive ({ { 1, 62 }, false }).has_value());
    CHECK (map.learningTarget() == 1);

    const auto learned = map.receive ({ { 1, 62 }, true });
    REQUIRE (learned.has_value());
    CHECK (learned->target == 1);
    CHECK (learned->learned);
    CHECK (learned->on);
    CHECK_FALSE (map.learningTarget().has_value());

    const auto next = map.receive ({ { 1, 62 }, true });
    REQUIRE (next.has_value());
    CHECK_FALSE (next->learned);

    const auto released = map.receive ({ { 1, 62 }, false });
    REQUIRE (released.has_value());
    CHECK (released->target == 1);
    CHECK_FALSE (released->on);

    CHECK_FALSE (map.receive ({ { 2, 62 }, true }).has_value()); // autre canal : autre note
}

TEST_CASE ("Raccourcis REC : une note ne sert qu'une touche et inversement", "[recshortcuts]")
{
    RecNoteMap map;
    map.assign (0, { 1, 60 });
    map.assign (1, { 1, 60 }); // la note passe a REC2
    CHECK_FALSE (map.noteOf (0).has_value());
    CHECK (map.noteOf (1) == MidiNote { 1, 60 });

    map.assign (1, { 1, 64 }); // REC2 change de note
    CHECK (map.noteOf (1) == MidiNote { 1, 64 });
    CHECK_FALSE (map.targetOf ({ 1, 60 }).has_value());

    map.assign (5, { 1, 10 });    // touche inconnue
    map.assign (2, { 17, 10 });   // canal invalide
    map.assign (2, { 1, 128 });   // note invalide
    CHECK_FALSE (map.noteOf (2).has_value());

    map.forget (1);
    CHECK_FALSE (map.noteOf (1).has_value());
}

TEST_CASE ("Raccourcis REC : les attributions se gardent et se relisent", "[recshortcuts]")
{
    RecNoteMap map;
    map.assign (0, { 2, 60 });
    map.assign (2, { 1, 72 });

    RecNoteMap restored;
    restored.restore (map.serialise());
    CHECK (restored.noteOf (0) == MidiNote { 2, 60 });
    CHECK_FALSE (restored.noteOf (1).has_value());
    CHECK (restored.noteOf (2) == MidiNote { 1, 72 });

    restored.restore ("n'importe quoi\n");
    CHECK_FALSE (restored.noteOf (0).has_value());
}
