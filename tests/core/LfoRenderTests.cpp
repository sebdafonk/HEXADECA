#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "AllocationTracker.h"
#include "SamplerTestSupport.h"
#include "VoiceTestSupport.h"
#include "ReferenceFingerprint.h"

#include <decatrack/core/render/RenderCompare.h>

#include <memory>

using namespace decatrack;
using model::LfoField;
using model::ParamId;

namespace
{
    constexpr int kStep = 6000;        // 48 kHz, 120 BPM
    constexpr float kCentre = 0.70710678f; // pan au centre

    int leftOf (int track) { return trackOutputBus (track) * kChannelsPerBus; }

    model::TrackSound& soundOf (model::Project& project, int track)
    {
        return project.editPart (0, project.pattern (0, 0).partIndex).track (track);
    }

    void setLfo (model::TrackSound& sound, int lfo, float dest, float wave, float depth, float trig,
                 float speed = 64.0f, float mult = 3.0f)
    {
        sound.setParam (model::lfoParam (lfo, LfoField::Dest), dest);
        sound.setParam (model::lfoParam (lfo, LfoField::Wave), wave);
        sound.setParam (model::lfoParam (lfo, LfoField::Depth), depth);
        sound.setParam (model::lfoParam (lfo, LfoField::Trig), trig);
        sound.setParam (model::lfoParam (lfo, LfoField::Speed), speed);
        sound.setParam (model::lfoParam (lfo, LfoField::Mult), mult);
    }

    // T1 sur le slot Flex 0, trigs Sample aux pas donnés, Gate gate pas.
    model::Project makeProject (std::initializer_list<int> steps, float gate)
    {
        model::Project project;
        auto& sound = soundOf (project, 0);
        sound.machine = model::MachineType::Flex;
        sound.sampleSlot = 0;
        sound.setParam (ParamId::Gate, gate);

        for (int s : steps)
            project.editPattern (0, 0).step (0, s).trig = model::TrigType::Sample;

        return project;
    }

    render::MultiChannelBuffer makeNoise (std::int64_t frames)
    {
        render::MultiChannelBuffer buffer (1, frames);
        std::uint32_t seed = 3u;

        for (std::int64_t k = 0; k < frames; ++k)
        {
            seed = seed * 1664525u + 1013904223u;
            buffer.channel (0)[k] = static_cast<float> (static_cast<double> (seed >> 8) / 16777216.0 - 0.5);
        }

        return buffer;
    }

    // Deux pistes et les trois LFO sur toutes sortes de destinations, avec un trig Lock.
    model::Project makeBusyProject()
    {
        auto project = makeProject ({ 0, 4 }, 3.0f);
        auto& t1 = soundOf (project, 0);
        t1.setParam (ParamId::FilterType, 1.0f);
        t1.setParam (ParamId::FilterFreq, 1500.0f);
        t1.setParam (ParamId::FilterReso, 0.4f);
        setLfo (t1, 0, 1.0f, 1.0f, 0.05f, 0.0f, 48.0f, 15.0f); // Pitch, SINE, libre, 6 Hz
        setLfo (t1, 1, 4.0f, 0.0f, 0.5f, 1.0f, 64.0f, 4.0f);   // FREQ, TRI, TRIG, deux cycles par noire
        setLfo (t1, 2, 8.0f, 7.0f, 0.4f, 0.0f, 16.0f, 3.0f);   // MIDG, DSGN, libre

        auto& t2 = soundOf (project, 1);
        t2.machine = model::MachineType::Flex;
        t2.sampleSlot = 0;
        setLfo (t2, 0, 3.0f, 6.0f, 1.0f, 0.0f, 64.0f, 5.0f);  // PAN, RND
        setLfo (t2, 1, 10.0f, 0.0f, 0.3f, 2.0f);              // STRT, TRI, HOLD
        setLfo (t2, 2, 2.0f, 4.0f, -0.6f, 3.0f);              // VOL, EXP, ONE

        auto& pattern = project.editPattern (0, 0);
        pattern.step (1, 1).trig = model::TrigType::Sample;
        pattern.step (1, 5).trig = model::TrigType::Sample;
        pattern.step (0, 2).trig = model::TrigType::Lock;
        pattern.step (0, 2).setLock (model::lfoParam (0, LfoField::Depth), 0.2f);
        pattern.step (0, 2).setLock (model::lfoParam (1, LfoField::Speed), 32.0f);
        return project;
    }
}

TEST_CASE ("Engine lfo modulates the volume of a note", "[core][lfo][render]")
{
    test::VoiceSampleFixture fixture ("lfo_volume", test::makeConstant (1, 96000, 0.5f), 48000);
    auto project = makeProject ({ 0 }, 16.0f);
    setLfo (soundOf (project, 0), 0, 2.0f, 2.0f, 1.0f, 0.0f); // VOL, SQR, libre : un cycle par noire

    const auto out = test::renderSamplerProject (project, fixture, { 512 }, 1.0);
    const int ch = leftOf (0);

    // Volume 0.8 : +0.5 (borné à 1) sur la première moitié du cycle, -0.5 sur la seconde.
    CHECK (out.sample (ch, 6000) == Catch::Approx (0.5f * kCentre * 1.0f).epsilon (1e-4));
    CHECK (out.sample (ch, 18000) == Catch::Approx (0.5f * kCentre * 0.3f).epsilon (1e-4));
    CHECK (out.sample (ch, 30000) == Catch::Approx (0.5f * kCentre * 1.0f).epsilon (1e-4));
}

TEST_CASE ("Engine lfo in trig mode restarts at each note", "[core][lfo][render]")
{
    test::VoiceSampleFixture fixture ("lfo_trig", test::makeConstant (1, 96000, 0.5f), 48000);
    auto project = makeProject ({ 0, 8 }, 8.0f);
    setLfo (soundOf (project, 0), 0, 2.0f, 5.0f, -1.0f, 1.0f); // VOL, RAMP descendante, TRIG, profondeur -1

    const auto out = test::renderSamplerProject (project, fixture, { 256 }, 1.5);
    const int ch = leftOf (0);

    // Au trig : volume 0.8 - 0.5 ; la rampe remonte vers 0.8 en une noire ; le trig suivant la relance.
    const float atTrig = out.sample (ch, 200);
    CHECK (atTrig == Catch::Approx (0.5f * kCentre * (0.8f - 0.5f * (1.0f - 200.0f / 24000.0f))).epsilon (5e-3));
    CHECK (out.sample (ch, 8 * kStep - 1000) > 2.0f * atTrig);
    CHECK (out.sample (ch, 8 * kStep + 200) == Catch::Approx (atTrig).epsilon (1e-4));
}

TEST_CASE ("Engine lfo on start moves the note start at the trig", "[core][lfo][render]")
{
    test::VoiceSampleFixture fixture ("lfo_start", test::makeRamp (2, 48000), 48000);
    auto project = makeProject ({ 0 }, 4.0f);
    setLfo (soundOf (project, 0), 0, 10.0f, 2.0f, 1.0f, 1.0f); // STRT, SQR (+1 au départ), TRIG

    const auto out = test::renderSamplerProject (project, fixture, { 512 }, 0.5);

    // Start 0 + 0.5 : la note part de la trame 24000 (la rampe vaut trame / 65536).
    const float expected = (24000.0f + 500.0f) / 65536.0f * 0.8f * kCentre;
    CHECK (out.sample (leftOf (0), 500) == Catch::Approx (expected).epsilon (1e-4));
}

TEST_CASE ("Inactive lfos leave the render unchanged", "[core][lfo][render]")
{
    test::VoiceSampleFixture fixture ("lfo_inactive", makeNoise (48000), 48000);
    const auto plain = makeProject ({ 0, 4 }, 2.0f);
    auto withLfo = plain;
    setLfo (soundOf (withLfo, 0), 0, 1.0f, 1.0f, 0.0f, 1.0f); // destination sans profondeur
    setLfo (soundOf (withLfo, 0), 1, 0.0f, 2.0f, 1.0f, 0.0f); // profondeur sans destination

    const auto a = test::renderSamplerProject (plain, fixture, { 512 }, 1.0);
    const auto b = test::renderSamplerProject (withLfo, fixture, { 512 }, 1.0);
    CHECK (render::compareRenders (a, b).identical);
}

TEST_CASE ("Engine lfo render does not depend on block size and does not allocate", "[core][lfo][render][realtime]")
{
    test::VoiceSampleFixture fixture ("lfo_blocks", makeNoise (96000), 44100, 3000);
    auto project = makeBusyProject();
    soundOf (project, 0).machine = model::MachineType::Static;

    // Profondeur du LFO 1 de T1 entre le trig Lock (pas 2) et le trig Sample suivant (pas 4).
    double lockedDepth = 0.0;
    const auto regular = test::renderSamplerProject (project, fixture, { 512 }, 1.0,
                                                     [&] (const render::SamplerProcessor& s, std::int64_t start)
                                                     {
                                                         if (start >= 3 * kStep && start < 3 * kStep + 512)
                                                             lockedDepth = s.trackLfos (0).params().lfos[0].depth;
                                                     });
    CHECK (lockedDepth == Catch::Approx (0.2));
    const auto irregular = test::renderSamplerProject (project, fixture, { 1, 37, 512, 100, 4096, 3, 31, 33 }, 1.0);
    CHECK (render::compareRenders (regular, irregular).identical);

    rt::SnapshotExchange<model::Project> projects;
    projects.publish (std::make_unique<model::Project> (project));
    render::SamplerProcessor sampler (projects, fixture.manager);
    render::OfflineRenderer renderer;
    render::RenderSettings settings;
    settings.seconds = 1.0;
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
    CHECK (sampler.trackLfos (0).isActive());
    CHECK (sampler.trackLfos (0).params().lfos[0].depth == Catch::Approx (0.05)); // part, reprise au trig du pas 4
    CHECK (sampler.trackLfos (1).isActive());
}

TEST_CASE ("Lfo render matches its stored fingerprint", "[core][lfo][reference]")
{
    // Toutes les formes calculées sans fonction de la bibliothèque C : même empreinte en Debug et
    // Release.
    test::VoiceSampleFixture fixture ("lfo_reference", makeNoise (96000), 48000);
    const auto out = test::renderSamplerProject (makeBusyProject(), fixture, { 512 }, 0.5);

    constexpr std::uint64_t kLfoFingerprint = 0x1d39b6a0979d985full; // valeur fixée au module 2.5
    INFO ("empreinte 0x" << std::hex << render::fingerprint (out));
    CHECK (test::referenceFingerprint (out) == kLfoFingerprint);
}
