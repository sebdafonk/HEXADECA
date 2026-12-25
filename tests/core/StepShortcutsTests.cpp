#include <decatrack/core/control/StepShortcuts.h>
#include <decatrack/core/session/PatternEditing.h>

#include <catch2/catch_test_macros.hpp>

#include <string>

using namespace decatrack::control;

TEST_CASE ("Raccourcis AZERTY : deux rangees pour les seize pas", "[raccourcis]")
{
    STATIC_REQUIRE (kNumStepShortcuts == decatrack::session::kStepsPerPage);

    CHECK (stepOfKey ('A') == 0);
    CHECK (stepOfKey ('a') == 0);
    CHECK (stepOfKey ('I') == 7);
    CHECK (stepOfKey ('Q') == 8);
    CHECK (stepOfKey ('F') == 11);
    CHECK (stepOfKey ('K') == 15);

    CHECK_FALSE (stepOfKey ('W').has_value()); // mode Fill
    CHECK_FALSE (stepOfKey ('O').has_value());
    CHECK_FALSE (stepOfKey (' ').has_value());
    CHECK_FALSE (stepOfKey (0).has_value());
}

TEST_CASE ("Raccourcis AZERTY : la repetition automatique est ignoree", "[raccourcis]")
{
    HeldStepKeys keys;
    CHECK (keys.press (2));
    CHECK_FALSE (keys.press (2));
    CHECK (keys.held (2));
    CHECK_FALSE (keys.press (-1));
    CHECK_FALSE (keys.press (kNumStepShortcuts));
}

TEST_CASE ("Raccourcis AZERTY : seules les touches relachees sont rendues", "[raccourcis]")
{
    HeldStepKeys keys;
    keys.press (0);  // A
    keys.press (8);  // Q
    keys.press (15); // K

    std::string released;
    const auto record = [&] (int step) { released += std::to_string (step) + " "; };

    CHECK (keys.releaseUnless ([] (char c) { return c == 'Q'; }, record));
    CHECK (released == "0 15 ");
    CHECK (keys.held (8));
    CHECK_FALSE (keys.held (0));
    CHECK (keys.press (0)); // de nouveau disponible

    released.clear();
    CHECK (keys.releaseUnless ([] (char) { return false; }, record));
    CHECK (released == "0 8 ");
    CHECK_FALSE (keys.releaseUnless ([] (char) { return false; }, record));
}

TEST_CASE ("Lettres tenues : les pas vises et ce qui reste en suspens", "[raccourcis]")
{
    StepHolds holds;
    CHECK (holds.steps() == 0);
    CHECK (holds.release (0).step == -1);

    holds.press (0, 16);       // A, page 2
    holds.press (2, 18, true); // E sur un pas occupe
    holds.press (-1, 3);
    holds.press (4, 64);
    CHECK (holds.steps() == ((std::uint64_t { 1 } << 16) | (std::uint64_t { 1 } << 18)));

    const auto first = holds.release (2);
    CHECK (first.step == 18);
    CHECK (first.remove);
    CHECK_FALSE (first.toggleRec);
    CHECK (holds.steps() == (std::uint64_t { 1 } << 16));
    CHECK (holds.release (2).step == -1);
}

TEST_CASE ("Lettres tenues : Maj garde le trig, un verrou annule la bascule REC", "[raccourcis]")
{
    StepHolds holds;
    holds.press (2, 2, true);
    holds.press (3, 3, false, true); // Maj + R

    holds.keepTrigs();
    CHECK_FALSE (holds.release (2).remove);
    CHECK (holds.release (3).toggleRec); // rien verrouille : un simple appui

    holds.press (3, 3, false, true);
    holds.markLocked();
    CHECK_FALSE (holds.release (3).toggleRec);

    holds.press (1, 1, true);
    holds.cancel();
    CHECK (holds.steps() == 0);
    CHECK_FALSE (holds.release (1).remove);
}
