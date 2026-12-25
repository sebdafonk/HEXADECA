#include <decatrack/core/control/MidiLearn.h>

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstdint>

using namespace decatrack::control;

TEST_CASE ("MIDI learn : seuls les changements de controleur sont lus", "[midi]")
{
    const std::array<std::uint8_t, 3> cc { 0xb2, 21, 100 };
    const auto message = parseControlChange (cc.data(), 3);
    REQUIRE (message.has_value());
    CHECK (message->control == MidiControl { 3, 21 });
    CHECK (message->value == 100);

    const std::array<std::uint8_t, 3> note { 0x92, 60, 100 };
    CHECK_FALSE (parseControlChange (note.data(), 3).has_value());
    CHECK_FALSE (parseControlChange (cc.data(), 2).has_value());
    CHECK_FALSE (parseControlChange (nullptr, 3).has_value());
}

TEST_CASE ("MIDI learn : la valeur couvre 0..1 avec un milieu exact", "[midi]")
{
    CHECK (unitFromValue (0) == 0.0f);
    CHECK (unitFromValue (64) == 0.5f);
    CHECK (unitFromValue (127) == 1.0f);
    CHECK (unitFromValue (-1) == 0.0f);
    CHECK (unitFromValue (200) == 1.0f);

    for (int v = 1; v < 128; ++v)
        CHECK (unitFromValue (v) > unitFromValue (v - 1));
}

TEST_CASE ("MIDI learn : le prochain controleur recu est attribue au reglage choisi", "[midi]")
{
    MidiLearnMap map;
    CHECK_FALSE (map.receive ({ 1, 21 }, 64).has_value()); // rien d'attribue

    map.startLearning (kCrossfaderTarget);
    CHECK (map.learningTarget() == kCrossfaderTarget);

    const auto learned = map.receive ({ 1, 21 }, 127);
    REQUIRE (learned.has_value());
    CHECK (learned->learned);
    CHECK (learned->target == kCrossfaderTarget);
    CHECK (learned->value == 1.0f);
    CHECK_FALSE (map.learningTarget().has_value());

    const auto next = map.receive ({ 1, 21 }, 0);
    REQUIRE (next.has_value());
    CHECK_FALSE (next->learned);
    CHECK (next->value == 0.0f);

    CHECK_FALSE (map.receive ({ 2, 21 }, 0).has_value()); // autre canal
    CHECK_FALSE (map.receive ({ 1, 22 }, 0).has_value()); // autre numero
}

TEST_CASE ("MIDI learn : un controleur par reglage et un reglage par controleur", "[midi]")
{
    MidiLearnMap map;
    map.assign (knobTarget (0), { 1, 7 });
    map.assign (knobTarget (1), { 1, 7 }); // le controleur change de reglage
    CHECK_FALSE (map.controlOf (knobTarget (0)).has_value());
    CHECK (map.controlOf (knobTarget (1)) == MidiControl { 1, 7 });
    CHECK (map.targetOf ({ 1, 7 }) == knobTarget (1));

    map.assign (knobTarget (1), { 1, 8 }); // le reglage change de controleur
    CHECK_FALSE (map.targetOf ({ 1, 7 }).has_value());

    map.forget (knobTarget (1));
    CHECK_FALSE (map.targetOf ({ 1, 8 }).has_value());
}

TEST_CASE ("MIDI learn : messages de mode et cibles hors bornes ignores", "[midi]")
{
    MidiLearnMap map;
    map.startLearning (kCrossfaderTarget);
    CHECK_FALSE (map.receive ({ 1, 123 }, 0).has_value()); // All Notes Off
    CHECK (map.learningTarget() == kCrossfaderTarget);     // toujours en attente
    map.stopLearning();

    map.startLearning (kNumMidiTargets);
    CHECK_FALSE (map.learningTarget().has_value());
    map.assign (-1, { 1, 1 });
    map.assign (kCrossfaderTarget, { 17, 1 });
    CHECK (map.serialise().empty());
}

TEST_CASE ("MIDI learn : les attributions se relisent et les lignes invalides sont ignorees", "[midi]")
{
    MidiLearnMap map;
    map.assign (kCrossfaderTarget, { 1, 21 });
    map.assign (knobTarget (kNumKnobTargets - 1), { 16, 119 });

    MidiLearnMap other;
    other.assign (knobTarget (0), { 2, 2 }); // remplacee par la lecture
    other.restore (map.serialise());
    CHECK (other.controlOf (kCrossfaderTarget) == MidiControl { 1, 21 });
    CHECK (other.controlOf (knobTarget (kNumKnobTargets - 1)) == MidiControl { 16, 119 });
    CHECK_FALSE (other.controlOf (knobTarget (0)).has_value());

    other.restore ("99 1 1\n2 0 5\n3 1 200\nn'importe quoi");
    CHECK (other.serialise().empty());
}
