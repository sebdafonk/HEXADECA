#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "MixerTestSupport.h"

#include <decatrack/core/mix/MixTargets.h>
#include <decatrack/core/mix/Mixer.h>

#include <cmath>

using namespace decatrack;
using test::leftChannelOf;
using test::mixInputLeft;
using test::mixInputRight;
using test::rightChannelOf;

namespace
{
    model::Project withMix (int track, model::TrackMix mix, model::Project project = {})
    {
        project.setTrackMix (track, mix);
        return project;
    }

    render::MultiChannelBuffer mixOnce (const model::Project& project, std::uint32_t activeOutputs = 0)
    {
        mix::Mixer mixer;
        test::MixRunSettings settings;
        settings.activeTrackOutputs = activeOutputs;
        return test::runMixer (mixer, { { 0, project } }, settings);
    }

    // Somme exacte des pistes retenues, dans l'ordre des pistes (comme le mixeur), gains gL / gR.
    template <typename Gain>
    bool mainIsSumOf (const render::MultiChannelBuffer& out, Gain gain)
    {
        for (std::int64_t k = 0; k < out.numFrames(); ++k)
        {
            float l = 0.0f, r = 0.0f;

            for (int t = 0; t < kNumTracks; ++t)
            {
                const auto g = gain (t);
                l += mixInputLeft (t, k) * g.left;
                r += mixInputRight (t, k) * g.right;
            }

            if (out.sample (0, k) != l || out.sample (1, k) != r)
                return false;
        }

        return true;
    }

    bool separateIs (const render::MultiChannelBuffer& out, int track, mix::StereoGains g)
    {
        for (std::int64_t k = 0; k < out.numFrames(); ++k)
            if (out.sample (leftChannelOf (track), k) != mixInputLeft (track, k) * g.left
                || out.sample (rightChannelOf (track), k) != mixInputRight (track, k) * g.right)
                return false;

        return true;
    }

    constexpr mix::StereoGains kUnity { 1.0f, 1.0f };
    constexpr mix::StereoGains kSilent { 0.0f, 0.0f };
}

TEST_CASE ("Mixer decibel gains are exact at 0 dB and close to the formula", "[core][mix]")
{
    CHECK (mix::decibelsToGain (0.0f) == 1.0f);
    CHECK (mix::decibelsToGain (model::kMixLevelMinDb) == 0.0f);
    CHECK (mix::decibelsToGain (-1000.0f) == 0.0f);
    CHECK (mix::decibelsToGain (std::nanf ("")) == 0.0f);
    CHECK (mix::decibelsToGain (20.0f) == mix::decibelsToGain (model::kMixLevelMaxDb));

    for (const float db : { -60.0f, -20.0f, -6.0f, -0.5f, 3.0f, 6.0f })
        CHECK (mix::decibelsToGain (db) == Catch::Approx (std::pow (10.0, db / 20.0)).epsilon (1e-6));

    CHECK (mix::balanceGains (0.0f).left == 1.0f);
    CHECK (mix::balanceGains (0.0f).right == 1.0f);
    CHECK (mix::balanceGains (0.25f).left == 0.75f);
    CHECK (mix::balanceGains (0.25f).right == 1.0f);
    CHECK (mix::balanceGains (-1.0f).left == 1.0f);
    CHECK (mix::balanceGains (-1.0f).right == 0.0f);
}

TEST_CASE ("Mixer routing resolves auto from host outputs", "[core][mix]")
{
    using model::TrackRouting;

    for (const bool active : { false, true })
    {
        CHECK (mix::resolveRouting (TrackRouting::Main, active).main);
        CHECK_FALSE (mix::resolveRouting (TrackRouting::Main, active).separate);
        CHECK_FALSE (mix::resolveRouting (TrackRouting::Separate, active).main);
        CHECK (mix::resolveRouting (TrackRouting::Separate, active).separate);
        CHECK (mix::resolveRouting (TrackRouting::Both, active).main);
        CHECK (mix::resolveRouting (TrackRouting::Both, active).separate);
        CHECK (mix::resolveRouting (TrackRouting::Auto, active).separate);
    }

    CHECK (mix::resolveRouting (TrackRouting::Auto, false).main);
    CHECK_FALSE (mix::resolveRouting (TrackRouting::Auto, true).main);
}

TEST_CASE ("Mixer default settings pass every track unchanged", "[core][mix]")
{
    const auto out = mixOnce ({});

    CHECK (mainIsSumOf (out, [] (int) { return kUnity; }));

    for (int t = 0; t < kNumTracks; ++t)
        CHECK (separateIs (out, t, kUnity));
}

TEST_CASE ("Mixer routes tracks to main and separate outputs", "[core][mix]")
{
    using model::TrackRouting;
    constexpr int a = 0, b = 1, c = 2, d = kNumTracks - 1;

    model::Project project;
    project = withMix (a, { .routing = TrackRouting::Main }, project);
    project = withMix (b, { .routing = TrackRouting::Separate }, project);
    project = withMix (c, { .routing = TrackRouting::Both }, project);

    SECTION ("no output activated by the host")
    {
        const auto out = mixOnce (project);
        CHECK (mainIsSumOf (out, [&] (int t) { return t == b ? kSilent : kUnity; }));
        CHECK (separateIs (out, a, kSilent));
        CHECK (separateIs (out, b, kUnity));
        CHECK (separateIs (out, c, kUnity));
        CHECK (separateIs (out, d, kUnity));
    }

    SECTION ("auto tracks leave the main mix when the host activates their output")
    {
        const auto active = mix::trackOutputBit (a) | mix::trackOutputBit (c) | mix::trackOutputBit (d);
        const auto out = mixOnce (project, active);
        CHECK (mainIsSumOf (out, [&] (int t) { return t == b || t == d ? kSilent : kUnity; }));
        CHECK (separateIs (out, a, kSilent)); // Main : jamais vers la sortie, même active
        CHECK (separateIs (out, c, kUnity));
        CHECK (separateIs (out, d, kUnity));
    }
}

TEST_CASE ("Mixer level and balance are applied exactly", "[core][mix]")
{
    constexpr int track = 3;
    const float level = mix::decibelsToGain (-6.0f);
    const auto out = mixOnce (withMix (track, { .levelDb = -6.0f, .balance = 0.5f }));

    const mix::StereoGains expected { 0.5f * level, 1.0f * level };
    CHECK (mainIsSumOf (out, [&] (int t) { return t == track ? expected : kUnity; }));
    CHECK (separateIs (out, track, expected));
    CHECK (separateIs (out, track + 1, kUnity));
}

TEST_CASE ("Mixer pre fader tap ignores level and balance", "[core][mix]")
{
    constexpr int track = 1;
    const auto out = mixOnce (withMix (track, { .levelDb = -12.0f, .balance = -1.0f, .tap = model::SeparateTap::PreFader }));
    const float level = mix::decibelsToGain (-12.0f);

    CHECK (separateIs (out, track, kUnity));
    CHECK (mainIsSumOf (out, [&] (int t) { return t == track ? mix::StereoGains { level, 0.0f } : kUnity; }));
}

TEST_CASE ("Mixer mute and solo silence main and separate outputs", "[core][mix]")
{
    constexpr int muted = 0, soloA = 1, soloB = 4, soloMuted = 5;
    model::Project project;
    project = withMix (muted, { .mute = true }, project);
    project = withMix (soloA, { .solo = true }, project);
    project = withMix (soloB, { .solo = true, .tap = model::SeparateTap::PreFader }, project);
    project = withMix (soloMuted, { .mute = true, .solo = true }, project);

    const auto out = mixOnce (project);
    const auto audible = [&] (int t) { return t == soloA || t == soloB; };

    CHECK (mainIsSumOf (out, [&] (int t) { return audible (t) ? kUnity : kSilent; }));

    for (int t = 0; t < kNumTracks; ++t)
        CHECK (separateIs (out, t, audible (t) ? kUnity : kSilent));

    SECTION ("mute alone keeps the other tracks")
    {
        const auto single = mixOnce (withMix (muted, { .mute = true }));
        CHECK (mainIsSumOf (single, [&] (int t) { return t == muted ? kSilent : kUnity; }));
        CHECK (separateIs (single, muted, kSilent));
    }
}

TEST_CASE ("Mixer master level scales only the main mix", "[core][mix]")
{
    model::Project project;
    project.setMasterLevel (-3.0f);
    const auto out = mixOnce (project);
    const float master = mix::decibelsToGain (-3.0f);

    for (std::int64_t k = 0; k < out.numFrames(); ++k)
    {
        float l = 0.0f;

        for (int t = 0; t < kNumTracks; ++t)
            l += mixInputLeft (t, k);

        REQUIRE (out.sample (0, k) == l * master);
    }

    for (int t = 0; t < kNumTracks; ++t)
        CHECK (separateIs (out, t, kUnity));
}

TEST_CASE ("Mixer ignores missing output channels", "[core][mix]")
{
    mix::Mixer mixer;
    test::MixRunSettings mainOnly;
    mainOnly.numChannels = kChannelsPerBus;
    const auto narrow = test::runMixer (mixer, { { 0, {} } }, mainOnly);
    const auto full = mixOnce ({});

    for (std::int64_t k = 0; k < full.numFrames(); ++k)
    {
        REQUIRE (narrow.sample (0, k) == full.sample (0, k));
        REQUIRE (narrow.sample (1, k) == full.sample (1, k));
    }

    // Pointeurs nuls (bus désactivés par l'hôte) : ignorés aussi.
    std::vector<float> left (64, 0.25f), right (64, -0.25f), mainL (64), mainR (64);
    std::vector<float*> channels (kNumOutputChannels, nullptr);
    channels[0] = mainL.data();
    channels[1] = mainR.data();
    const render::AudioBlockView view { channels.data(), kNumOutputChannels, 64 };

    mixer.prepare (48000.0);
    mixer.beginBlock (model::Project {}, 0);

    for (int t = 0; t < kNumTracks; ++t)
        mixer.addTrack (t, left.data(), right.data(), 64, view, 0);

    mixer.endBlock (view);
    CHECK (mainL[63] == 0.25f * kNumTracks);
    CHECK (mainR[0] == -0.25f * kNumTracks);
}
