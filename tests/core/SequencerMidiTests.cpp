#include <catch2/catch_test_macros.hpp>

#include "AllocationTracker.h"
#include "SequencerTestSupport.h"

#include <decatrack/core/seq/Sequencer.h>

#include <algorithm>
#include <cstdint>
#include <vector>

using namespace decatrack;
using namespace decatrack::test;

namespace
{
    // Écoute sans allouer (pour le test « zéro allocation »).
    struct CountingListener final : seq::SequencerListener
    {
        void onTrig (const seq::TrigEvent&) noexcept override { ++trigs; }
        void onNoteOff (int, int, int, int) noexcept override { ++offs; }
        int trigs = 0;
        int offs = 0;
    };
}

TEST_CASE ("Sequencer MIDI notes follow pitch, volume, gate and track channel", "[core][seq][midi]")
{
    model::Project project;
    project.setTrackMidiChannel (0, 5);
    auto& pattern = project.editPattern (0, 0);
    addTrigs (pattern, 0, { 0 });
    pattern.step (0, 0).setLock (model::ParamId::Pitch, 7.0f);
    pattern.step (0, 0).setLock (model::ParamId::Volume, 0.5f);
    pattern.step (0, 0).setLock (model::ParamId::Gate, 2.0f);
    addTrigs (pattern, 1, { 0, 2 });
    project.editPart (0, pattern.partIndex).track (1).setParam (model::ParamId::Gate, 4.0f);

    SeqRun run;
    run.totalSamples = 8 * kStep;
    const auto rec = runSequencer (project, run);
    const int channel2 = project.trackMidiChannel (1);

    const std::vector<SeqEvent> expected {
        { true, 0, 0, 0, 0, 2 * kStep, 5, 67, 64 },              // 60 + 7 ; 0.5 x 127 = 63.5 -> 64
        { true, 0, 1, 0, 0, 4 * kStep, channel2, 60, 102 },      // Volume 0.8 par défaut -> 101.6 -> 102
        { false, 2 * kStep, 0, -1, 0, 0, 5, 67, 0 },             // fin du Gate de T1
        { false, 2 * kStep, 1, -1, 0, 0, channel2, 60, 0 },      // monophonie : coupée par le trig suivant
        { true, 2 * kStep, 1, 2, 2, 4 * kStep, channel2, 60, 102 },
        { false, 6 * kStep, 1, -1, 0, 0, channel2, 60, 0 },      // fin du Gate, dans un bloc suivant
    };

    CHECK (rec.events == expected);
}

TEST_CASE ("Sequencer stops notes and drops a swung step when the transport stops", "[core][seq][midi]")
{
    model::Project project;
    auto& pattern = project.editPattern (0, 0);
    pattern.setSwing (75);
    addTrigs (pattern, 0, { 0 });
    pattern.step (0, 0).setLock (model::ParamId::Gate, 64.0f);
    addTrigs (pattern, 1, { 1 }); // pas 1 (6000) retardé à 9000

    Transport transport;
    transport.prepare (48000.0);
    seq::Sequencer sequencer;
    test::SeqRecorder rec;
    constexpr int kBlock = 512;

    const auto play = [&] (bool playing, int blocks)
    {
        transport.setInternalPlaying (playing);

        for (int b = 0; b < blocks; ++b, rec.blockStart += kBlock)
        {
            transport.beginBlock (nullptr, kBlock);
            sequencer.process (transport, project, rec);
        }
    };

    play (true, 16);  // jusqu'à 8192 : le pas 1 est en attente (9000)
    play (false, 4);  // arrêt au bloc qui commence à 8192
    const std::int64_t restart = rec.blockStart;
    play (true, 20);

    const auto offs = std::count_if (rec.events.begin(), rec.events.end(), [] (const SeqEvent& e) { return ! e.noteOn; });
    CHECK (offs == 1);
    CHECK (rec.events[1] == SeqEvent { false, 16 * kBlock, 0, -1, 0, 0, 1, 60, 0 });
    CHECK (rec.trigSamples (0) == std::vector<std::int64_t> { 0, restart });
    CHECK (rec.trigSamples (1) == std::vector<std::int64_t> { restart + 9000 });
}

TEST_CASE ("Sequencer processes blocks without allocating", "[core][seq][realtime]")
{
    model::Project project;
    auto& pattern = project.editPattern (0, 0);
    pattern.setSwing (70);
    pattern.setTrackLength (2, 5);

    for (int t = 0; t < kNumTracks; ++t)
        addAllSteps (pattern, t);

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

        test::ScopedAllocationCounter counter;
        transport.beginBlock (nullptr, b % 2 == 0 ? 512 : 77);
        sequencer.process (transport, project, listener);
        allocations += counter.allocations();
    }

    CHECK (allocations == 0);
    CHECK (listener.trigs > 100);
    CHECK (listener.offs == listener.trigs);
}
