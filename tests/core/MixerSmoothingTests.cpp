#include <catch2/catch_test_macros.hpp>

#include "AllocationTracker.h"
#include "MixerTestSupport.h"

#include <decatrack/core/mix/GainRamp.h>
#include <decatrack/core/mix/Mixer.h>
#include <decatrack/core/render/RenderCompare.h>

#include <cmath>

using namespace decatrack;

namespace
{
    // Rendu du mixeur avec une seule piste à 1.0 constant (gauche et droite) : la sortie est le gain.
    std::vector<float> gainCurve (const std::vector<test::MixChange>& changes, std::int64_t frames,
                                  std::vector<int> blockSizes = { 256 })
    {
        mix::Mixer mixer;
        mixer.prepare (48000.0);
        std::vector<float> curve;
        std::vector<float> ones (static_cast<std::size_t> (frames), 1.0f), mainL (ones.size()), mainR (ones.size());
        std::vector<float*> channels { mainL.data(), mainR.data() };
        std::int64_t position = 0;
        std::size_t index = 0;

        while (position < frames)
        {
            std::int64_t size = std::min<std::int64_t> (blockSizes[index++ % blockSizes.size()], frames - position);
            const model::Project* project = nullptr;

            for (const auto& c : changes)
                if (c.at <= position) project = &c.project;
                else size = std::min (size, c.at - position);

            std::vector<float*> shifted { channels[0] + position, channels[1] + position };
            const render::AudioBlockView view { shifted.data(), 2, static_cast<int> (size) };
            mixer.beginBlock (*project, 0);
            mixer.addTrack (0, ones.data(), ones.data(), static_cast<int> (size), view, 0);

            for (int t = 1; t < kNumTracks; ++t)
                mixer.skipTrack (t, static_cast<int> (size));

            mixer.endBlock (view);
            position += size;
        }

        return mainL;
    }

    model::Project levelProject (float db, bool mute = false)
    {
        model::Project p;
        p.setTrackMix (0, { .levelDb = db, .mute = mute });
        return p;
    }
}

TEST_CASE ("Gain ramp skip equals stepping sample by sample", "[core][mix]")
{
    mix::GainRamp stepped, skipped;
    stepped.reset (1.0f);
    skipped.reset (1.0f);
    stepped.setTarget (0.3f, 960);
    skipped.setTarget (0.3f, 960);

    for (int i = 0; i < 517; ++i)
        stepped.next();

    skipped.skip (517);
    CHECK (stepped.current() == skipped.current());

    stepped.setTarget (0.9f, 960); // en pleine rampe : repart de la valeur courante
    CHECK (stepped.current() == skipped.current());

    skipped.skip (5000);
    CHECK (skipped.current() == 0.3f);
    CHECK_FALSE (skipped.isRamping());
}

TEST_CASE ("Mixer gain changes ramp linearly without jumps", "[core][mix]")
{
    constexpr std::int64_t change = 1000, unmute = change + 400, frames = 4000;
    const auto curve = gainCurve ({ { 0, levelProject (0.0f) }, { change, levelProject (0.0f, true) },
                                    { unmute, levelProject (-6.0f) } }, frames);

    const int ramp = static_cast<int> (std::lround (mix::kMixRampSeconds * 48000.0));
    CHECK (ramp == 960);

    // Avant le changement : gain 1 exact ; le premier échantillon de la rampe vaut encore 1.
    CHECK (curve[change - 1] == 1.0f);
    CHECK (curve[change] == 1.0f);

    float maxStep = 0.0f;

    for (std::size_t k = 1; k < curve.size(); ++k)
        maxStep = std::max (maxStep, std::fabs (curve[k] - curve[k - 1]));

    INFO ("plus grand saut entre deux echantillons : " << maxStep);
    CHECK (maxStep <= 1.0f / ramp + 1e-6f);

    // La rampe vers -6 dB repart de la valeur atteinte pendant le mute, puis tient la cible exacte.
    CHECK (std::fabs (curve[unmute] - (curve[unmute - 1] - 1.0f / ramp)) < 1e-6f);
    CHECK (curve[unmute + ramp] == mix::decibelsToGain (-6.0f));
    CHECK (curve[frames - 1] == mix::decibelsToGain (-6.0f));
}

TEST_CASE ("Mixer first block takes its settings without a ramp", "[core][mix]")
{
    const auto curve = gainCurve ({ { 0, levelProject (-6.0f) } }, 300);
    CHECK (curve[0] == mix::decibelsToGain (-6.0f));
    CHECK (curve[299] == mix::decibelsToGain (-6.0f));
}

TEST_CASE ("Mixer render does not depend on block size", "[core][mix]")
{
    model::Project a, b, c;
    a.setTrackMix (0, { .levelDb = -3.0f, .balance = 0.4f });
    a.setTrackMix (2, { .routing = model::TrackRouting::Separate });
    b = a;
    b.setTrackMix (1, { .mute = true });
    b.setTrackMix (3, { .levelDb = -10.0f, .solo = true, .tap = model::SeparateTap::PreFader });
    b.setMasterLevel (-2.0f);
    c = a;
    c.setTrackMix (0, { .levelDb = 4.0f, .balance = -0.7f, .routing = model::TrackRouting::Main });

    const std::vector<test::MixChange> changes { { 0, a }, { 700, b }, { 1500, c }, { 3100, a } };

    test::MixRunSettings regular;
    regular.frames = 4800;
    regular.activeTrackOutputs = mix::trackOutputBit (2) | mix::trackOutputBit (5);
    regular.sounding = [] (int t, std::int64_t k) { return t % 3 != 1 || (k / 640) % 2 == 0; };

    auto irregular = regular;
    irregular.blockSizes = { 1, 37, 512, 100, 4096, 3 };

    mix::Mixer m1, m2;
    const auto x = test::runMixer (m1, changes, regular);
    const auto y = test::runMixer (m2, changes, irregular);
    const auto diff = render::compareRenders (x, y);

    INFO ("ecart max " << diff.maxAbsDifference << " canal " << diff.channel << " trame " << diff.frame);
    CHECK (diff.identical);
}

TEST_CASE ("Mixer processes blocks without allocating", "[core][mix][realtime]")
{
    model::Project quiet, loud;
    quiet.setTrackMix (0, { .levelDb = -20.0f, .solo = true });
    loud.setMasterLevel (-1.0f);
    loud.setTrackMix (4, { .balance = 1.0f, .routing = model::TrackRouting::Both });

    mix::Mixer mixer;
    mixer.prepare (48000.0);

    std::vector<float> left (512, 0.5f), right (512, -0.5f);
    std::vector<float> storage (static_cast<std::size_t> (kNumOutputChannels) * 512);
    std::vector<float*> channels;

    for (int c = 0; c < kNumOutputChannels; ++c)
        channels.push_back (storage.data() + c * 512);

    const render::AudioBlockView view { channels.data(), kNumOutputChannels, 512 };
    std::size_t allocations = 0;

    for (int block = 0; block < 20; ++block)
    {
        test::ScopedAllocationCounter counter;
        mixer.beginBlock (block % 3 == 0 ? quiet : loud, block % 2 == 0 ? 0u : 0x5u);

        for (int t = 0; t < kNumTracks; ++t)
        {
            mixer.addTrack (t, left.data(), right.data(), 300, view, 0);
            mixer.skipTrack (t, 212);
        }

        mixer.endBlock (view);
        allocations += counter.allocations();
    }

    CHECK (allocations == 0);
}

TEST_CASE ("Mixer meters report post fader peaks until read", "[core][mix]")
{
    model::Project project;
    project.setTrackMix (0, { .levelDb = -6.0f, .routing = model::TrackRouting::Separate });
    project.setMasterLevel (6.0f);

    mix::Mixer mixer;
    test::MixRunSettings settings;
    settings.frames = 2000;
    settings.sounding = [] (int t, std::int64_t) { return t < 2; };
    test::runMixer (mixer, { { 0, project } }, settings);

    auto& meters = mixer.meters();
    const float level = mix::decibelsToGain (-6.0f);
    const auto track0 = meters.takePeak (0);

    // Entrée : dents de scie de -0.5 à presque +0.5 (gauche), moitié à droite.
    CHECK (track0.left == 0.5f * level);
    CHECK (track0.right == 0.25f * level);
    CHECK (meters.takePeak (1).left == 0.5f);
    CHECK (meters.takePeak (2).left == 0.0f);

    // Mix : seule la piste 1 (T0 va à sa sortie seulement), master +6 dB.
    const auto main = meters.takePeak (mix::MixerMeters::kMainMeter);
    CHECK (main.left == 0.5f * mix::decibelsToGain (6.0f));
    CHECK_FALSE (meters.clipped (mix::MixerMeters::kMainMeter));

    // Lue une fois : remise à zéro.
    CHECK (meters.takePeak (0).left == 0.0f);

    meters.publish (mix::MixerMeters::kMainMeter, 1.5f, 0.2f);
    CHECK (meters.clipped (mix::MixerMeters::kMainMeter));
    CHECK (meters.takePeak (mix::MixerMeters::kMainMeter).left == 1.5f);
    CHECK (meters.clipped (mix::MixerMeters::kMainMeter));
    meters.clearClip (mix::MixerMeters::kMainMeter);
    CHECK_FALSE (meters.clipped (mix::MixerMeters::kMainMeter));
}
