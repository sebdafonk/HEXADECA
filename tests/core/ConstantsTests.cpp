#include <catch2/catch_test_macros.hpp>

#include <decatrack/core/Constants.h>
#include <decatrack/core/Version.h>

using namespace decatrack;

TEST_CASE ("Disposition des bus de sortie", "[core][bus]")
{
    REQUIRE (kNumTracks == 16);
    REQUIRE (kNumOutputBuses == kNumTracks + 2);
    REQUIRE (kNumOutputChannels == 36);
    REQUIRE (kCueOutputBus == kNumTracks + 1);
    REQUIRE (kMainOutputBus == 0);

    for (int track = 0; track < kNumTracks; ++track)
    {
        CHECK (trackOutputBus (track) == track + 1);
        CHECK (trackOutputBus (track) != kMainOutputBus);
    }

    CHECK (trackOutputBus (kNumTracks - 1) == kCueOutputBus - 1);
}

TEST_CASE ("Canal MIDI par piste", "[core][midi]")
{
    for (int track = 0; track < kNumTracks; ++track)
    {
        CHECK (defaultTrackMidiChannel (track) == track + 1);
        CHECK (defaultTrackMidiChannel (track) >= 1);
        CHECK (defaultTrackMidiChannel (track) <= kNumMidiChannels);
    }
}

// Noms de tests en ASCII : CTest repasse le nom à Catch2 en ligne de commande (encodage Windows).
TEST_CASE ("Version renseignee", "[core]")
{
    REQUIRE_FALSE (versionString().empty());
}
