#include <catch2/catch_test_macros.hpp>

#include "AllocationTracker.h"
#include "SequencerTestSupport.h"

using namespace decatrack;
using namespace decatrack::test;
using model::ConditionType;

namespace
{
    constexpr std::int64_t kBar = 16 * kStep;      // pattern de 16 pas
    constexpr std::int64_t kTwentyFourth = 250;    // 1/24 de pas à 48 kHz, 120 BPM

    model::TrigCondition cond (ConditionType type, int a = 0, int b = 0)
    {
        return model::makeCondition (static_cast<int> (type), a, b);
    }

    void addMicro (model::Pattern& pattern, int track, int step, int micro)
    {
        pattern.step (track, step).trig = model::TrigType::Sample;
        pattern.step (track, step).setMicroTiming (micro);
    }

    struct CountingListener final : seq::SequencerListener
    {
        int trigs = 0, locks = 0, offs = 0;
        void onTrig (const seq::TrigEvent&) noexcept override { ++trigs; }
        void onLockTrig (const seq::TrigEvent&) noexcept override { ++locks; }
        void onNoteOff (int, int, int, int) noexcept override { ++offs; }
    };
}

TEST_CASE ("Micro timing shifts trigs by 24ths of a step", "[core][seq][utime]")
{
    model::Project project;
    auto& pattern = project.editPattern (0, 0);
    addMicro (pattern, 0, 1, 6);    // en retard d'un quart de pas
    addMicro (pattern, 1, 2, -12);  // en avance d'un demi-pas
    addMicro (pattern, 2, 0, -5);   // premier pas : à l'heure au départ, en avance ensuite
    addMicro (pattern, 3, 15, 23);  // déborde presque sur le pas 1 du tour suivant

    SeqRun run;
    run.totalSamples = 2 * kBar + kStep;
    const auto rec = runSequencer (project, run);

    CHECK (rec.trigSamples (0) == multiples (kBar, 2, kStep + 6 * kTwentyFourth));
    CHECK (rec.trigSamples (1) == multiples (kBar, 2, 2 * kStep - 12 * kTwentyFourth));
    CHECK (rec.trigSamples (2) == std::vector<std::int64_t> { 0, kBar - 5 * kTwentyFourth, 2 * kBar - 5 * kTwentyFourth });
    CHECK (rec.trigSamples (3) == multiples (kBar, 2, 15 * kStep + 23 * kTwentyFourth));
}

TEST_CASE ("Micro timing adds to the swing delay", "[core][seq][utime][swing]")
{
    model::Project project;
    auto& pattern = project.editPattern (0, 0);
    pattern.setSwing (75); // pas impairs : + un demi-pas (3000)
    addMicro (pattern, 0, 1, -23);
    addMicro (pattern, 1, 2, 23);
    addMicro (pattern, 2, 3, 23);

    SeqRun run;
    run.totalSamples = kBar;
    const auto rec = runSequencer (project, run);

    CHECK (rec.trigSamples (0) == std::vector<std::int64_t> { kStep + 3000 - 23 * kTwentyFourth });
    CHECK (rec.trigSamples (1) == std::vector<std::int64_t> { 2 * kStep + 23 * kTwentyFourth });
    CHECK (rec.trigSamples (2) == std::vector<std::int64_t> { 3 * kStep + 3000 + 23 * kTwentyFourth });
}

TEST_CASE ("Micro timing moves the MIDI note and keeps its gate", "[core][seq][utime][midi]")
{
    model::Project project;
    auto& pattern = project.editPattern (0, 0);
    addMicro (pattern, 4, 3, -8);
    addMicro (pattern, 4, 4, 0);  // en avance, le pas 3 joue avant ; le pas 4 le coupe
    pattern.step (4, 3).setLock (model::ParamId::Gate, 4.0f);

    SeqRun run;
    run.totalSamples = kBar;
    const auto rec = runSequencer (project, run);

    std::vector<SeqEvent> track;
    for (const auto& e : rec.events)
        if (e.track == 4)
            track.push_back (e);

    REQUIRE (track.size() == 4);
    CHECK (track[0].noteOn);
    CHECK (track[0].sample == 3 * kStep - 8 * kTwentyFourth);
    CHECK (track[0].gate == 4 * kStep);
    CHECK (track[0].channel == 5);
    CHECK_FALSE (track[1].noteOn); // monophonie : coupée par le pas 4
    CHECK (track[1].sample == 4 * kStep);
    CHECK (track[2].noteOn);
    CHECK (track[2].sample == 4 * kStep);
    CHECK_FALSE (track[3].noteOn);
    CHECK (track[3].sample == 5 * kStep);
}

TEST_CASE ("Micro timed and conditional events do not depend on block size", "[core][seq][utime][cond]")
{
    model::Project project;
    auto& pattern = project.editPattern (0, 0);
    pattern.setSwing (61);
    pattern.setScale (model::PatternScale::ThreeHalves);
    pattern.setTrackLength (3, 7);

    for (int s = 0; s < 16; ++s)
    {
        addMicro (pattern, 0, s, (s * 7) % 47 - 23);
        addMicro (pattern, 3, s % 7, s % 2 == 0 ? -s : s);
    }

    pattern.step (0, 5).condition = cond (ConditionType::Probability, 40);
    pattern.step (0, 6).condition = cond (ConditionType::Pre);
    pattern.step (3, 2).condition = cond (ConditionType::Ratio, 1, 3);
    pattern.step (5, 9).trig = model::TrigType::Lock;
    pattern.step (5, 9).setLock (model::ParamId::Pan, 1.0f);
    pattern.step (5, 9).setMicroTiming (-17);
    pattern.step (0, 3).setLock (model::ParamId::Gate, 0.5f);

    SeqRun regular;
    regular.totalSamples = 6 * 48000;
    SeqRun irregular = regular;
    irregular.blockSizes = { 1, 37, 512, 100, 4096, 3, 6000 };
    SeqRun host = regular;
    host.hostStartPpq = 0.0;
    host.blockSizes = { 441, 13 };

    const auto a = runSequencer (project, regular);
    const auto b = runSequencer (project, irregular);
    const auto c = runSequencer (project, host);

    CHECK (a.events.size() > 100);
    CHECK (a.lockTrigs.size() >= 4);
    CHECK (a.events == b.events);
    CHECK (a.lockTrigs == b.lockTrigs);
    CHECK (a.events == c.events);
    CHECK (a.lockTrigs == c.lockTrigs);
}

TEST_CASE ("Early trigs are dropped when the transport stops or jumps", "[core][seq][utime]")
{
    model::Project project;
    auto& pattern = project.editPattern (0, 0);
    addMicro (pattern, 0, 1, -20); // programmé au pas 0, tombe 3/24 de pas après

    Transport transport;
    transport.prepare (48000.0);
    transport.setInternalPlaying (true);
    seq::Sequencer sequencer;
    SeqRecorder recorder;

    transport.beginBlock (nullptr, 100); // pas 0 : le pas 1 est programmé pour l'échantillon 1000
    sequencer.process (transport, project, recorder);
    transport.setInternalPlaying (false);
    transport.beginBlock (nullptr, 2000);
    sequencer.process (transport, project, recorder);

    CHECK (recorder.events.empty());
}

TEST_CASE ("Conditions and micro timing process blocks without allocating", "[core][seq][utime][cond][realtime]")
{
    model::Project project;
    auto& pattern = project.editPattern (0, 0);
    pattern.setSwing (70);
    pattern.setTrackLength (2, 5);

    for (int t = 0; t < kNumTracks; ++t)
        for (int s = 0; s < pattern.length; ++s)
        {
            addMicro (pattern, t, s, ((t + 3) * (s + 5)) % 47 - 23);
            pattern.step (t, s).condition = model::conditionChoice ((t * 16 + s) % model::numConditionChoices());
        }

    Transport transport;
    transport.prepare (48000.0);
    transport.setInternalPlaying (true);
    seq::Sequencer sequencer;
    CountingListener listener;
    std::size_t allocations = 0;

    for (int b = 0; b < 400; ++b)
    {
        if (b == 300)
            transport.setInternalPlaying (false);

        sequencer.setFill (b % 50 < 25);
        test::ScopedAllocationCounter counter;
        transport.beginBlock (nullptr, b % 2 == 0 ? 512 : 77);
        sequencer.process (transport, project, listener);
        allocations += counter.allocations();
    }

    CHECK (allocations == 0);
    CHECK (listener.trigs > 40);
    CHECK (sequencer.skippedTrigs() > 50);
    CHECK (listener.offs == listener.trigs);
}
