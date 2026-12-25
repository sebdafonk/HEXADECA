#include <catch2/catch_test_macros.hpp>

#include <AllocationTracker.h>
#include <decatrack/core/rt/AudioThreadLog.h>

#include <string>
#include <vector>

using namespace decatrack::rt;
using decatrack::test::ScopedAllocationCounter;

TEST_CASE ("AudioThreadLog formats placeholders", "[core][rt][log]")
{
    AudioThreadLog log (16);
    log.log ("demarrage");
    log.log ("piste {} : {} voix, gain {}", 3, 12, 0.5);
    log.log ("trop de valeurs {}", 1, 2);
    log.log ("pas assez {} {}", 7);

    std::vector<std::string> lines;
    const auto count = log.drain ([&] (const LogEntry& e) { lines.push_back (formatLogEntry (e)); });

    REQUIRE (count == 4);
    CHECK (lines[0] == "demarrage");
    CHECK (lines[1] == "piste 3 : 12 voix, gain 0.5");
    CHECK (lines[2] == "trop de valeurs 1 2");
    CHECK (lines[3] == "pas assez 7 {}");
}

TEST_CASE ("AudioThreadLog counts dropped messages when full", "[core][rt][log]")
{
    AudioThreadLog log (4);

    for (int i = 0; i < 10; ++i)
        log.log ("message {}", i);

    CHECK (log.droppedCount() == 6);

    std::vector<std::uint64_t> sequences;
    log.drain ([&] (const LogEntry& e) { sequences.push_back (e.sequence); });

    REQUIRE (sequences.size() == 4);
    CHECK (sequences.front() == 0);
    CHECK (sequences.back() == 3);
}

TEST_CASE ("AudioThreadLog log call does not allocate", "[core][rt][log][alloc]")
{
    AudioThreadLog log (256);

    ScopedAllocationCounter counter;

    for (int i = 0; i < 200; ++i)
        log.log ("bloc {} : {} echantillons", i, 512);

    for (int i = 0; i < 100; ++i)
        log.log ("debordement");    // file pleine : compté, sans allocation

    CHECK (counter.allocations() == 0);
}
