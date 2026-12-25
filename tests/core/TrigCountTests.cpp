#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "AllocationTracker.h"
#include "SamplerTestSupport.h"
#include "SequencerTestSupport.h"
#include "ReferenceFingerprint.h"

#include <decatrack/core/midi/PatternExport.h>
#include <decatrack/core/render/RenderCompare.h>
#include <decatrack/core/session/ControlMapping.h>

#include <cmath>

// TRIG COUNT (module 2a) : départs répétés d'un trig entre lui et le pas suivant.
using namespace decatrack;
using namespace decatrack::test;
using model::ParamId;
using Samples = std::vector<std::int64_t>;

namespace
{
    // Le même projet, rendu audio : T1 joue une rampe, avec TRIG COUNT, retrig et slide de volume.
    constexpr std::uint64_t kTrigCountBufferFingerprint = 0x6f0b82e9e892820bull;

    model::Step& trigWithCount (model::Pattern& pattern, int track, int step, int count)
    {
        auto& s = pattern.step (track, step);
        s.trig = model::TrigType::Sample;
        s.setLock (ParamId::TrigCount, static_cast<float> (count));
        return s;
    }

    Samples run (const model::Project& project, std::int64_t length, std::vector<int> blocks = { 512 }, int track = 0)
    {
        SeqRun settings;
        settings.totalSamples = length;
        settings.blockSizes = std::move (blocks);
        return runSequencer (project, settings).trigSamples (track);
    }
}

TEST_CASE ("Trig count spreads the trig up to the next step", "[core][seq][trigcount]")
{
    model::Project project;
    auto& pattern = project.editPattern (0, 0);
    trigWithCount (pattern, 0, 0, 4);
    addTrigs (pattern, 0, { 2 });

    for (const auto& blocks : { std::vector<int> { 512 }, std::vector<int> { 1, 37, 4096, 3 } })
        CHECK (run (project, 30000, blocks) == Samples { 0, 1500, 3000, 4500, 12000 });

    // Sans verrou : le réglage de la piste, pour tous ses trigs Sample.
    project.editPart (0, 0).track (0).setParam (ParamId::TrigCount, 2.0f);
    CHECK (run (project, 18000) == Samples { 0, 1500, 3000, 4500, 12000, 15000 });
}

TEST_CASE ("Trig count follows swing and micro timing", "[core][seq][trigcount]")
{
    model::Project project;
    auto& pattern = project.editPattern (0, 0);
    trigWithCount (pattern, 0, 0, 3).setMicroTiming (12);  // trig à 3000, pas suivant à 6000
    trigWithCount (pattern, 0, 4, 3).setMicroTiming (-12); // trig à 21000, pas suivant à 30000

    for (const auto& blocks : { std::vector<int> { 512 }, std::vector<int> { 37, 1, 4096 } })
        CHECK (run (project, 36000, blocks) == Samples { 3000, 4000, 5000, 21000, 24000, 27000 });

    pattern.setSwing (75); // les pas impairs sont retardés d'un demi-pas
    trigWithCount (pattern, 1, 0, 2); // pas suivant à 9000
    trigWithCount (pattern, 1, 1, 2); // de 9000 à 12000
    CHECK (run (project, 15000, { 512 }, 1) == Samples { 0, 4500, 9000, 10500 });
}

TEST_CASE ("Trig count is cut by the next trig and keeps the condition of the trig", "[core][seq][trigcount]")
{
    model::Project project;
    auto& pattern = project.editPattern (0, 0);
    trigWithCount (pattern, 0, 0, 8);
    trigWithCount (pattern, 0, 1, 1).setMicroTiming (-12); // coupe à 3000
    auto& skipped = trigWithCount (pattern, 1, 0, 4);
    skipped.condition = model::makeCondition (static_cast<int> (model::ConditionType::Fill));
    pattern.step (2, 0).trig = model::TrigType::Lock; // sans note : pas de départ répété
    pattern.step (2, 0).setLock (ParamId::TrigCount, 4.0f);

    CHECK (run (project, 12000) == Samples { 0, 750, 1500, 2250, 3000 });
    CHECK (run (project, 12000, { 512 }, 1).empty());
    CHECK (run (project, 12000, { 512 }, 2).empty());

    SeqRun fill;
    fill.fill = true;
    fill.totalSamples = 6000;
    CHECK (runSequencer (project, fill).trigSamples (1) == Samples { 0, 1500, 3000, 4500 });
}

TEST_CASE ("Trig count restarts the retrig at each start", "[core][seq][trigcount][retrig]")
{
    model::Project project;
    auto& pattern = project.editPattern (0, 0);
    auto& short_ = trigWithCount (pattern, 0, 0, 2); // départs à 0 et 3000
    short_.setLock (ParamId::RetrigCount, 1.0f);
    short_.setLock (ParamId::RetrigTime, 0.25f);
    auto& long_ = trigWithCount (pattern, 1, 0, 2); // le second départ coupe le retrig du premier
    long_.setLock (ParamId::RetrigCount, 64.0f);
    long_.setLock (ParamId::RetrigTime, 0.375f);
    addTrigs (pattern, 1, { 1 });

    CHECK (run (project, 12000) == Samples { 0, 1500, 3000, 4500 });
    CHECK (run (project, 9000, { 512 }, 1) == Samples { 0, 2250, 3000, 5250, 6000 });
}

TEST_CASE ("Trig count does not allocate", "[core][seq][trigcount][realtime]")
{
    struct Counter final : seq::SequencerListener
    {
        int trigs = 0;
        void onTrig (const seq::TrigEvent&) noexcept override { ++trigs; }
    };

    model::Project project;
    auto& pattern = project.editPattern (0, 0);
    pattern.setSwing (70);

    for (int t = 0; t < kNumTracks; ++t)
        for (int s = 0; s < pattern.length; ++s)
            trigWithCount (pattern, t, s, 8).setLock (ParamId::RetrigCount, 4.0f);

    Transport transport;
    transport.prepare (48000.0);
    transport.setInternalPlaying (true);
    seq::Sequencer sequencer;
    Counter listener;
    std::size_t allocations = 0;

    for (int b = 0; b < 200; ++b)
    {
        ScopedAllocationCounter counter;
        transport.beginBlock (nullptr, b % 2 == 0 ? 512 : 4096);
        sequencer.process (transport, project, listener);
        allocations += counter.allocations();
    }

    CHECK (allocations == 0);
    CHECK (listener.trigs > 1000);
    CHECK (sequencer.skippedTrigs() == 0); // la file des trigs programmés n'a jamais débordé
}

TEST_CASE ("Trig count is exported to MIDI", "[core][midi][trigcount]")
{
    model::Project project;
    auto& pattern = project.editPattern (0, 0);
    trigWithCount (pattern, 0, 0, 4);
    trigWithCount (pattern, 0, 15, 4).setMicroTiming (-12); // les reprises dépassent le pas 16

    const auto sequence = midifile::exportSequence (project, {});
    REQUIRE (sequence.tracks.size() == 1);

    Samples starts;

    for (const auto& note : sequence.tracks[0].notes)
        starts.push_back (note.start);

    // 240 ticks par pas ; le pas 16 part à 3480 et répartit ses départs sur 1,5 pas.
    CHECK (starts == Samples { 0, 60, 120, 180, 3480, 3570, 3660, 3750 });
}

TEST_CASE ("Trig count is a knob of the TRIG panel", "[core][session][trigcount]")
{
    CHECK (session::pageParam (session::kTrigPage, 2) == ParamId::TrigCount);
    CHECK (session::knobToParam (ParamId::TrigCount, 0.0f) == 1.0f);
    CHECK (session::knobToParam (ParamId::TrigCount, 1.0f) == 8.0f);
    CHECK (session::knobToParam (ParamId::TrigCount, 3.2f / 7.0f) == 4.0f);
    CHECK (session::formatParam (ParamId::TrigCount, 3.0f) == "x3");
}

TEST_CASE ("Trig count reference render matches stored fingerprint", "[core][seq][render][reference][trigcount]")
{
    VoiceSampleFixture fixture ("seq_trig_count", makeRamp (2, 11025), 44100);
    model::Project project;
    auto& sound = project.editPart (0, 0).track (0);
    sound.sampleSlot = 0;
    sound.setParam (ParamId::Gate, 8.0f);
    auto& pattern = project.editPattern (0, 0);
    pattern.setSwing (60);
    auto& first = trigWithCount (pattern, 0, 0, 3);
    first.setLock (ParamId::RetrigCount, 1.0f);
    first.setLock (ParamId::RetrigTime, 0.125f);
    first.setLock (ParamId::Volume, 0.3f);
    first.slide = true;
    pattern.step (0, 2).trig = model::TrigType::Sample;
    trigWithCount (pattern, 0, 5, 8);

    const auto regular = renderSamplerProject (project, fixture);
    const auto irregular = renderSamplerProject (project, fixture, { 1, 37, 512, 100, 4096, 3 });
    CHECK (render::compareRenders (regular, irregular).identical);

    const auto print = test::referenceFingerprint (regular);
    INFO ("empreinte du tampon : 0x" << std::hex << print);
    CHECK (print == kTrigCountBufferFingerprint);
}

TEST_CASE ("Trig count keeps the slide of its step going", "[core][seq][render][trigcount][slide]")
{
    VoiceSampleFixture fixture ("seq_count_slide", makeConstant (1, 48000, 0.5f), 48000);
    model::Project project;
    auto& sound = project.editPart (0, 0).track (0);
    sound.sampleSlot = 0;
    sound.setParam (ParamId::Gate, 8.0f);
    auto& pattern = project.editPattern (0, 0);
    auto& first = trigWithCount (pattern, 0, 0, 1);
    first.setLock (ParamId::Volume, 1.0f);
    first.slide = true;
    pattern.step (0, 4).trig = model::TrigType::Lock;
    pattern.step (0, 4).setLock (ParamId::Volume, 0.0f);

    const auto level = [&] (std::int64_t sample)
    {
        const auto rendered = renderSamplerProject (project, fixture);
        return std::abs (rendered.channel (0)[sample]);
    };

    const float once = level (12000);
    first.setLock (ParamId::TrigCount, 4.0f); // départs à 0, 1500, 3000 et 4500
    CHECK (level (12000) == Catch::Approx (once).margin (0.02f));
}
