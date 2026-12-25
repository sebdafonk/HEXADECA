#include <catch2/catch_test_macros.hpp>

#include "AllocationTracker.h"
#include "SamplerTestSupport.h"
#include "VoiceTestSupport.h"
#include "ReferenceFingerprint.h"

#include <decatrack/core/render/DemoProject.h>
#include <decatrack/core/render/OfflineRenderer.h>
#include <decatrack/core/render/RenderCompare.h>
#include <decatrack/core/render/SamplerProcessor.h>
#include <decatrack/core/render/TestToneGenerator.h>

#include <cmath>
#include <memory>
#include <vector>

using namespace decatrack;
using namespace decatrack::render;

namespace
{
    // 48 kHz, 120 BPM : une double-croche = 6000 échantillons (au milieu d'un bloc de 512).
    constexpr int kStep = 6000;

    // Empreintes du rendu de référence des voix (projet de référence ci-dessous, 2 s, 48 kHz,
    // blocs de 512). À ne changer que si la voix change volontairement : réécouter le rendu
    // (decatrack_render --sample) puis mettre à jour ces valeurs.
    constexpr std::uint64_t kSamplerBufferFingerprint = 0x2424bba58afb0d01ull;
    constexpr std::uint64_t kSamplerMainWav16Fingerprint = 0xd9db7e547c59dc56ull;

    // Sample de référence calculé sans fonction de la bibliothèque C : stéréo, 44,1 kHz, 0,25 s.
    MultiChannelBuffer makeReferenceSample()
    {
        constexpr std::int64_t frames = 11025;
        MultiChannelBuffer buffer (2, frames);

        for (std::int64_t k = 0; k < frames; ++k)
        {
            const double decay = 1.0 - static_cast<double> (k) / static_cast<double> (frames);
            const double a = static_cast<double> (k) * 0.01;
            const double b = static_cast<double> (k) * 0.0137;
            buffer.channel (0)[k] = static_cast<float> (TestToneGenerator::waveform (a - std::floor (a)) * decay);
            buffer.channel (1)[k] = static_cast<float> (TestToneGenerator::waveform (b - std::floor (b)) * decay * 0.8);
        }

        return buffer;
    }

    void useSlotZero (model::Project& project, model::MachineType machine)
    {
        auto& part = project.editPart (0, project.pattern (0, 0).partIndex);

        for (int t = 0; t < kNumTracks; ++t)
        {
            part.track (t).machine = machine;
            part.track (t).sampleSlot = 0;
        }
    }

    // Projet de démo (voir DemoProject.h), toutes les pistes sur le slot 0, plus :
    // T1 Pitch -5.5 ; T2 ADSR 5/50/0.5/30 ms, Gate 3 pas ; T3 Start 0.1, Length 0.3, boucle,
    // Gate 2 pas ; T7 Release 100 ms.
    model::Project makeReferenceProject (model::MachineType machine)
    {
        using model::ParamId;
        auto project = makeDemoProject();
        useSlotZero (project, machine);

        auto& part = project.editPart (0, project.pattern (0, 0).partIndex);
        part.track (0).setParam (ParamId::Pitch, -5.5f);
        part.track (1).setParam (ParamId::Attack, 5.0f);
        part.track (1).setParam (ParamId::Decay, 50.0f);
        part.track (1).setParam (ParamId::Sustain, 0.5f);
        part.track (1).setParam (ParamId::Release, 30.0f);
        part.track (1).setParam (ParamId::Gate, 3.0f);
        part.track (2).setParam (ParamId::Start, 0.1f);
        part.track (2).setParam (ParamId::Length, 0.3f);
        part.track (2).setParam (ParamId::Loop, 1.0f);
        part.track (2).setParam (ParamId::Gate, 2.0f);
        part.track (6).setParam (ParamId::Release, 100.0f);
        return project;
    }

    MultiChannelBuffer renderProject (const model::Project& project, test::VoiceSampleFixture& fixture,
                                      std::vector<int> blockSizes = { 512 })
    {
        return test::renderSamplerProject (project, fixture, std::move (blockSizes));
    }

    int leftOf (int track) { return trackOutputBus (track) * kChannelsPerBus; }
    int rightOf (int track) { return leftOf (track) + 1; }
}

TEST_CASE ("Sampler notes start on the exact sample of their step", "[core][voice][render]")
{
    test::VoiceSampleFixture fixture ("sampler_onset", test::makeConstant (1, 48000, 0.5f), 48000);
    auto project = makeDemoProject();
    useSlotZero (project, model::MachineType::Flex);

    const auto out = renderProject (project, fixture);
    const float volume = model::paramInfo (model::ParamId::Volume).defaultValue;
    const float centre = voice::constantPowerPan (0.0f).left;

    // T1 : pas 0, 4, 8, 12. Gate 1 pas + release 10 ms, puis silence jusqu'au pas suivant.
    CHECK (channelStats (out, leftOf (0)).firstNonZero == 0);

    for (const int step : { 0, 4, 8, 12 })
    {
        CHECK (out.sample (leftOf (0), step * kStep) == 0.5f * volume * centre);

        if (step > 0)
            CHECK (out.sample (leftOf (0), step * kStep - 1) == 0.0f);
    }

    CHECK (out.sample (leftOf (0), kStep + 479) > 0.0f);
    CHECK (out.sample (leftOf (0), kStep + 480) == 0.0f);

    CHECK (channelStats (out, leftOf (1)).firstNonZero == 4 * kStep);  // T2
    CHECK (channelStats (out, leftOf (2)).firstNonZero == 2 * kStep);  // T3
    CHECK (channelStats (out, leftOf (3)).firstNonZero == 3 * kStep);  // T4

    // T5 : p-lock Pan -1, tout à gauche.
    CHECK (out.sample (leftOf (4), 7 * kStep) == 0.5f * volume);
    CHECK (channelStats (out, rightOf (4)).peak == 0.0f);

    CHECK (channelStats (out, leftOf (5)).peak == 0.0f);                  // T6 : trig Lock seul
    CHECK (out.sample (leftOf (6), 0) == 0.5f * 0.5f * centre);            // T7 : volume 0.5
    CHECK (out.sample (leftOf (9), 15 * kStep) == 0.5f * 0.25f * centre);

    for (int track = 7; track < kNumTracks; ++track)
        if (track != 9) CHECK (channelStats (out, leftOf (track)).peak == 0.0f);
}

TEST_CASE ("Sampler note parameters combine part values and locks", "[core][voice][render]")
{
    model::TrackSound sound;
    sound.setParam (model::ParamId::Pitch, 3.0f);
    sound.setParam (model::ParamId::Sustain, 0.4f);

    model::Step step;
    step.trig = model::TrigType::Sample;
    step.setLock (model::ParamId::Pitch, -2.0f);
    step.setLock (model::ParamId::Gate, 2.5f);
    step.setLock (model::ParamId::Loop, 1.0f);

    const auto p = SamplerProcessor::noteParams (sound, step, 6000.0);
    CHECK (p.pitch == -2.0);
    CHECK (p.sustain == static_cast<double> (0.4f));
    CHECK (p.gateSamples == 15000);
    CHECK (p.loop);
    CHECK (p.releaseMs == 10.0);
    CHECK (p.pan == 0.0f);
}

TEST_CASE ("Sampler render does not depend on block size", "[core][voice][render]")
{
    test::VoiceSampleFixture fixture ("sampler_blocks", makeReferenceSample(), 44100);

    for (const auto machine : { model::MachineType::Flex, model::MachineType::Static })
    {
        const auto project = makeReferenceProject (machine);
        const auto regular = renderProject (project, fixture);
        const auto irregular = renderProject (project, fixture, { 1, 37, 512, 100, 4096, 3 });
        const auto diff = compareRenders (regular, irregular);

        INFO ("ecart max " << diff.maxAbsDifference << " canal " << diff.channel << " trame " << diff.frame);
        CHECK (diff.identical);
    }

    CHECK (fixture.underruns() == 0);
}

TEST_CASE ("Sampler static playback equals flex playback", "[core][voice][render][stream]")
{
    // Preload court : les notes lisent aussi les blocs du disque.
    test::VoiceSampleFixture fixture ("sampler_static", makeReferenceSample(), 44100, 3000);

    const auto flex = renderProject (makeReferenceProject (model::MachineType::Flex), fixture);
    const auto stat = renderProject (makeReferenceProject (model::MachineType::Static), fixture);

    CHECK (compareRenders (flex, stat).identical);
    CHECK (fixture.underruns() == 0);
}

TEST_CASE ("Sampler processes blocks without allocating", "[core][voice][render][realtime]")
{
    test::VoiceSampleFixture fixture ("sampler_alloc", makeReferenceSample(), 44100, 3000);

    for (const auto machine : { model::MachineType::Flex, model::MachineType::Static })
    {
        rt::SnapshotExchange<model::Project> projects;
        projects.publish (std::make_unique<model::Project> (makeReferenceProject (machine)));

        SamplerProcessor sampler (projects, fixture.manager);
        OfflineRenderer renderer;

        RenderSettings settings;
        settings.seconds = 2.0;
        REQUIRE (renderer.prepare (settings, sampler));

        std::size_t allocations = 0;
        bool more = true;

        while (more)
        {
            fixture.service();
            test::ScopedAllocationCounter counter;
            more = renderer.processNextBlock();
            allocations += counter.allocations();
        }

        CHECK (allocations == 0);
        CHECK (sampler.notesStarted() > 0);
    }
}

TEST_CASE ("Sampler reference render matches stored fingerprints", "[core][voice][render][reference]")
{
    test::VoiceSampleFixture fixture ("sampler_reference", makeReferenceSample(), 44100);
    const auto out = renderProject (makeReferenceProject (model::MachineType::Flex), fixture);
    const auto mainWav = encodeWav (out, 0, kChannelsPerBus, 48000, WavSampleFormat::Pcm16);

    const auto bufferPrint = test::referenceFingerprint (out);
    const auto wavPrint = fingerprint (mainWav);

    INFO ("empreinte du tampon : 0x" << std::hex << bufferPrint);
    INFO ("empreinte du WAV 16 bits du mix : 0x" << std::hex << wavPrint);
    CHECK (bufferPrint == kSamplerBufferFingerprint);
    CHECK (wavPrint == kSamplerMainWav16Fingerprint);
}
