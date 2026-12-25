#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "VoiceTestSupport.h"
#include "ReferenceFingerprint.h"

#include <decatrack/core/model/ProjectSerializer.h>
#include <decatrack/core/render/DemoProject.h>
#include <decatrack/core/render/OfflineRenderer.h>
#include <decatrack/core/render/RenderCompare.h>
#include <decatrack/core/render/SamplerProcessor.h>

#include <climits>
#include <cstdint>
#include <memory>
#include <vector>

using namespace decatrack;
using namespace decatrack::render;

namespace
{
    constexpr std::int64_t kStep = 6000; // 48 kHz, 120 BPM, échelle 1

    // Empreintes du rendu de référence du séquenceur (projet ci-dessous : swing, échelle x3/2,
    // polymétrie ; 2 s, 48 kHz, blocs de 512). Audio : tous les bus ; MIDI : tous les messages.
    // À ne changer que si le séquenceur ou la voix changent volontairement.
    constexpr std::uint64_t kSequencerBufferFingerprint = 0x5b6931b6f2972997ull;
    constexpr std::uint64_t kSequencerMidiFingerprint = 0xf37291741668d2abull;
    // Le même projet, T4 avec son propre swing (70 %).
    constexpr std::uint64_t kTrackSwingBufferFingerprint = 0x8dccf5b34deba22full;
    constexpr std::uint64_t kTrackSwingMidiFingerprint = 0x65e42823617445a9ull;
    // Le même projet, T1 avec un retrig et un slide de volume et de filtre.
    constexpr std::uint64_t kRetrigSlideBufferFingerprint = 0x36abed5dd07bee2ull;

    struct AbsoluteMidi
    {
        std::int64_t sample;
        seq::MidiEvent event;
    };

    // Sert le streaming avant chaque bloc et relève le MIDI de chaque bloc en position absolue.
    class Driver final : public RenderProcessor
    {
    public:
        Driver (SamplerProcessor& wrapped, test::VoiceSampleFixture& samples) : inner (wrapped), fixture (samples) {}

        void prepare (double rate, int maxBlock, int channels) override { inner.prepare (rate, maxBlock, channels); }

        void process (Transport& transport, const AudioBlockView& output) noexcept override
        {
            fixture.service();
            inner.process (transport, output);

            for (const auto& e : inner.midiOutput())
                midi.push_back ({ position + e.offset, e });

            position += output.numSamples;
        }

        std::vector<AbsoluteMidi> midi;

    private:
        SamplerProcessor& inner;
        test::VoiceSampleFixture& fixture;
        std::int64_t position = 0;
    };

    void useSlotZero (model::Project& project)
    {
        auto& part = project.editPart (0, project.pattern (0, 0).partIndex);

        for (int t = 0; t < kNumTracks; ++t)
            part.track (t).sampleSlot = 0;
    }

    // Projet de démo, slot 0 partout, swing 60 %, échelle x3/2 (un pas = 4000 échantillons),
    // T1 sur 12 pas, T3 sur 6 pas, T2 Gate 3 pas.
    model::Project makeSequencerReference()
    {
        auto project = makeDemoProject();
        useSlotZero (project);

        auto& pattern = project.editPattern (0, 0);
        pattern.setSwing (60);
        pattern.setScale (model::PatternScale::ThreeHalves);
        pattern.setTrackLength (0, 12);
        pattern.setTrackLength (2, 6);
        project.editPart (0, pattern.partIndex).track (1).setParam (model::ParamId::Gate, 3.0f);
        return project;
    }

    struct Rendered
    {
        MultiChannelBuffer audio;
        std::vector<AbsoluteMidi> midi;
    };

    Rendered renderWith (const model::Project& project, test::VoiceSampleFixture& fixture,
                         std::vector<int> blockSizes = { 512 })
    {
        rt::SnapshotExchange<model::Project> projects;
        projects.publish (std::make_unique<model::Project> (project));

        SamplerProcessor sampler (projects, fixture.manager);
        Driver driver (sampler, fixture);
        OfflineRenderer renderer;

        RenderSettings settings;
        settings.seconds = 2.0;
        settings.blockSizes = std::move (blockSizes);
        REQUIRE (renderer.render (settings, driver));
        return { renderer.output(), driver.midi };
    }

    std::uint64_t midiFingerprint (const std::vector<AbsoluteMidi>& midi)
    {
        std::vector<std::uint8_t> bytes;

        for (const auto& m : midi)
        {
            for (std::size_t b = 0; b < sizeof (std::int64_t); ++b)
                bytes.push_back (static_cast<std::uint8_t> (static_cast<std::uint64_t> (m.sample) >> (CHAR_BIT * b)));

            bytes.push_back (m.event.status);
            bytes.push_back (m.event.note);
            bytes.push_back (m.event.velocity);
        }

        return fingerprint (bytes);
    }

    int leftOf (int track) { return trackOutputBus (track) * kChannelsPerBus; }
}

TEST_CASE ("Pattern timing settings are clamped", "[core][model][seq]")
{
    model::Pattern pattern;
    CHECK (pattern.stepPpq() == 0.25);
    CHECK (pattern.swingDelayPpq (0) == 0.0);
    CHECK (pattern.trackLength (0) == model::kDefaultPatternLength);

    pattern.setSwing (90);
    CHECK (pattern.swing == model::kMaxSwing);
    CHECK (pattern.swingDelayPpq (0) == 0.125);
    pattern.setSwing (20);
    CHECK (pattern.swing == model::kMinSwing);

    pattern.setScale (model::PatternScale::Two);
    CHECK (pattern.stepPpq() == 0.125);
    pattern.setScale (static_cast<model::PatternScale> (42));
    CHECK (pattern.scale == model::PatternScale::One);

    pattern.setTrackLength (3, 99);
    CHECK (pattern.trackLength (3) == model::kMaxSteps);
    pattern.setTrackLength (3, 7);
    pattern.setLength (32);
    CHECK (pattern.trackLength (3) == 7);
    CHECK (pattern.trackLength (4) == 32);
    pattern.setTrackLength (3, -5);
    CHECK (pattern.trackLength (3) == 32);
    pattern.setTrackLength (kNumTracks, 5); // piste invalide : ignorée
    CHECK (pattern.trackLength (kNumTracks - 1) == 32);
}

TEST_CASE ("Pattern timing settings survive save and load", "[core][model][serial][seq]")
{
    model::Project original;
    auto& pattern = original.editPattern (2, 3);
    pattern.setScale (model::PatternScale::ThreeQuarters);
    pattern.setSwing (66);
    pattern.setTrackLength (kNumTracks - 1, 12); // piste sans aucun pas : doit être écrite quand même
    pattern.setTrackSwing (1, 58);               // idem pour un swing seul
    original.editPattern (0, 1).setTrackLength (0, 64);

    const auto loaded = model::loadProject (model::saveProject (original));

    REQUIRE (loaded.ok());
    CHECK (loaded.project == original);
    CHECK (loaded.project.pattern (2, 3).trackLength (kNumTracks - 1) == 12);
    CHECK (loaded.project.pattern (2, 3).swing == 66);
    CHECK (loaded.project.pattern (2, 3).trackSwing (1) == 58);
    CHECK (loaded.project.pattern (0, 1).trackLength (0) == 64);
    CHECK (loaded.project.pattern (0, 0).scale == model::PatternScale::One);
}

TEST_CASE ("Sampler plays a newly published project from the next block", "[core][seq][render]")
{
    test::VoiceSampleFixture fixture ("seq_publish", test::makeConstant (1, 48000, 0.5f), 48000);

    auto silent = makeDemoProject();
    useSlotZero (silent);
    silent.editPattern (0, 0).step (0, 4).trig = model::TrigType::None;

    rt::SnapshotExchange<model::Project> projects;
    projects.publish (std::make_unique<model::Project> (silent));

    SamplerProcessor sampler (projects, fixture.manager);
    OfflineRenderer renderer;
    RenderSettings settings;
    settings.seconds = 1.0;
    REQUIRE (renderer.prepare (settings, sampler));

    // T1 joue le pas 0 avec le premier projet ; le second (avec le pas 4) arrive avant le pas 4.
    while (renderer.samplesRendered() < 2 * kStep)
        renderer.processNextBlock();

    projects.publish (std::make_unique<model::Project> (makeDemoProject()));
    auto edited = makeDemoProject();
    useSlotZero (edited);
    projects.publish (std::make_unique<model::Project> (edited)); // remplace le précédent, jamais lu

    while (renderer.processNextBlock())
    {
    }

    const auto& out = renderer.output();
    CHECK (out.sample (leftOf (0), 0) != 0.0f);
    CHECK (out.sample (leftOf (0), 4 * kStep - 1) == 0.0f);
    CHECK (out.sample (leftOf (0), 4 * kStep) != 0.0f);
    CHECK (projects.collectGarbage() == 1); // le premier projet, rendu par l'audio
}

TEST_CASE ("Sampler MIDI output matches the audio notes", "[core][seq][render][midi]")
{
    test::VoiceSampleFixture fixture ("seq_midi", test::makeConstant (1, 48000, 0.5f), 48000);
    auto project = makeDemoProject();
    useSlotZero (project);

    const auto [audio, midi] = renderWith (project, fixture);

    std::vector<std::int64_t> t1On, t4Notes;

    for (const auto& m : midi)
    {
        if (m.event.isNoteOn() && m.event.channel() == project.trackMidiChannel (0))
            t1On.push_back (m.sample);

        if (m.event.isNoteOn() && m.event.channel() == project.trackMidiChannel (3))
            t4Notes.push_back (m.event.note);
    }

    CHECK (t1On == std::vector<std::int64_t> { 0, 4 * kStep, 8 * kStep, 12 * kStep });
    CHECK (t4Notes == std::vector<std::int64_t> { 67, 67 }); // p-lock Pitch +7

    for (const auto sample : t1On)
    {
        CHECK (audio.sample (leftOf (0), sample) != 0.0f);

        if (sample > 0)
            CHECK (audio.sample (leftOf (0), sample - 1) == 0.0f);
    }

    // Chaque note se ferme (Gate 1 pas = 6000 échantillons, sauf la dernière note de T10).
    int ons = 0, offs = 0;

    for (const auto& m : midi)
        (m.event.isNoteOn() ? ons : offs) += 1;

    CHECK (ons == 15);
    CHECK (offs == ons - 1);
}

TEST_CASE ("Sequencer render with swing does not depend on block size", "[core][seq][render]")
{
    test::VoiceSampleFixture fixture ("seq_blocks", test::makeRamp (2, 11025), 44100);
    const auto project = makeSequencerReference();

    const auto regular = renderWith (project, fixture);
    const auto irregular = renderWith (project, fixture, { 1, 37, 512, 100, 4096, 3 });
    const auto diff = compareRenders (regular.audio, irregular.audio);

    INFO ("ecart max " << diff.maxAbsDifference << " canal " << diff.channel << " trame " << diff.frame);
    CHECK (diff.identical);
    CHECK (midiFingerprint (regular.midi) == midiFingerprint (irregular.midi));
}

TEST_CASE ("Sequencer reference render matches stored fingerprints", "[core][seq][render][reference]")
{
    test::VoiceSampleFixture fixture ("seq_reference", test::makeRamp (2, 11025), 44100);
    const auto rendered = renderWith (makeSequencerReference(), fixture);

    const auto audioPrint = test::referenceFingerprint (rendered.audio);
    const auto midiPrint = midiFingerprint (rendered.midi);

    // Positions attendues : un pas = 4000 échantillons, ticks impairs retardés de 0.2 pas = 800.
    const auto noteOns = [&] (int track)
    {
        std::vector<std::int64_t> samples;

        for (const auto& m : rendered.midi)
            if (m.event.isNoteOn() && m.event.channel() == defaultTrackMidiChannel (track))
                samples.push_back (m.sample);

        return samples;
    };

    CHECK (noteOns (0) == std::vector<std::int64_t> { 0, 16000, 32000, 48000, 64000, 80000 }); // 12 pas
    CHECK (noteOns (2) == std::vector<std::int64_t> { 8000, 32000, 56000, 80000 });            // 6 pas
    CHECK (noteOns (3) == std::vector<std::int64_t> { 12800, 44800, 76800 });                  // swing

    INFO ("empreinte du tampon : 0x" << std::hex << audioPrint);
    INFO ("empreinte du MIDI : 0x" << std::hex << midiPrint);
    CHECK (rendered.midi.size() > 20);
    CHECK (audioPrint == kSequencerBufferFingerprint);
    CHECK (midiPrint == kSequencerMidiFingerprint);
}

TEST_CASE ("Track swing reference render matches stored fingerprints", "[core][seq][render][reference]")
{
    test::VoiceSampleFixture fixture ("seq_track_swing", test::makeRamp (2, 11025), 44100);
    auto project = makeSequencerReference();
    project.editPattern (0, 0).setTrackSwing (3, 70);
    const auto rendered = renderWith (project, fixture);

    const auto audioPrint = test::referenceFingerprint (rendered.audio);
    const auto midiPrint = midiFingerprint (rendered.midi);

    INFO ("empreinte du tampon : 0x" << std::hex << audioPrint);
    INFO ("empreinte du MIDI : 0x" << std::hex << midiPrint);
    CHECK (audioPrint == kTrackSwingBufferFingerprint);
    CHECK (midiPrint == kTrackSwingMidiFingerprint);
}

TEST_CASE ("Retrig and slide reference render matches stored fingerprint", "[core][seq][render][reference]")
{
    test::VoiceSampleFixture fixture ("seq_retrig_slide", test::makeRamp (2, 11025), 44100);
    auto project = makeSequencerReference();
    auto& pattern = project.editPattern (0, 0);
    auto& first = pattern.step (0, 0);
    first.trig = model::TrigType::Sample;
    first.slide = true;
    first.setLock (model::ParamId::RetrigCount, 2.0f);
    first.setLock (model::ParamId::RetrigTime, 0.75f);
    first.setLock (model::ParamId::Volume, 0.2f);
    first.setLock (model::ParamId::FilterFreq, 400.0f);
    auto& sound = project.editPart (0, pattern.partIndex).track (0);
    sound.setParam (model::ParamId::FilterType, 1.0f);
    sound.setParam (model::ParamId::FilterFreq, 8000.0f);
    sound.setParam (model::ParamId::Gate, 8.0f);

    const auto rendered = renderWith (project, fixture);
    const auto irregular = renderWith (project, fixture, { 1, 37, 512, 100, 4096, 3 });
    CHECK (compareRenders (rendered.audio, irregular.audio).identical);

    const auto audioPrint = test::referenceFingerprint (rendered.audio);
    INFO ("empreinte du tampon : 0x" << std::hex << audioPrint);
    CHECK (audioPrint == kRetrigSlideBufferFingerprint);
}

TEST_CASE ("Slide moves a locked volume towards the next trig", "[core][seq][render][slide]")
{
    test::VoiceSampleFixture fixture ("seq_slide", test::makeConstant (1, 48000, 0.5f), 48000);
    model::Project project;
    auto& sound = project.editPart (0, 0).track (0);
    sound.sampleSlot = 0;
    sound.setParam (model::ParamId::Gate, 8.0f);
    auto& pattern = project.editPattern (0, 0);
    auto& first = pattern.step (0, 0);
    first.trig = model::TrigType::Sample;
    first.setLock (model::ParamId::Volume, 1.0f);
    pattern.step (0, 4).trig = model::TrigType::Lock;
    pattern.step (0, 4).setLock (model::ParamId::Volume, 0.0f);

    const auto level = [&] (std::int64_t sample)
    {
        const auto rendered = renderWith (project, fixture);
        return std::abs (rendered.audio.channel (0)[sample]);
    };

    const float held = level (12000);
    first.slide = true;
    const float start = level (600), middle = level (12000), end = level (23800);
    CHECK (held == Catch::Approx (start).margin (0.02f)); // sans slide, le volume ne bouge pas
    CHECK (middle == Catch::Approx (0.5f * start).margin (0.03f));
    CHECK (end < 0.03f * start);
}
