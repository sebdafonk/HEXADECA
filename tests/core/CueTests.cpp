#include <catch2/catch_test_macros.hpp>

#include "AllocationTracker.h"
#include "MixerTestSupport.h"

#include <decatrack/core/mix/MixTargets.h>
#include <decatrack/core/mix/Mixer.h>
#include <decatrack/core/model/ProjectSerializer.h>

#include <cmath>

using namespace decatrack;
using test::leftChannelOf;
using test::mixInputLeft;
using test::mixInputRight;
using test::rightChannelOf;

namespace
{
    constexpr int kCueLeft = kCueOutputBus * kChannelsPerBus;
    constexpr int kCueRight = kCueLeft + 1;

    model::Project withMix (model::Project project, int track, model::TrackMix mix)
    {
        project.setTrackMix (track, mix);
        return project;
    }

    render::MultiChannelBuffer mixOnce (const model::Project& project, test::MixRunSettings settings = {})
    {
        mix::Mixer mixer;
        return test::runMixer (mixer, { { 0, project } }, settings);
    }

    bool silent (const render::MultiChannelBuffer& out, int channel)
    {
        for (std::int64_t k = 0; k < out.numFrames(); ++k)
            if (out.sample (channel, k) != 0.0f)
                return false;

        return true;
    }

    // La Cue vaut exactement la somme, dans l'ordre des pistes, des pistes retenues x gain.
    template <typename Gain>
    bool cueIsSumOf (const render::MultiChannelBuffer& out, Gain gain)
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

            if (out.sample (kCueLeft, k) != l || out.sample (kCueRight, k) != r)
                return false;
        }

        return true;
    }
}

TEST_CASE ("Cue bus follows the track outputs", "[core][cue]")
{
    CHECK (kCueOutputBus == trackOutputBus (kNumTracks - 1) + 1);
    CHECK (kNumOutputChannels == (kNumTracks + 2) * kChannelsPerBus);
}

TEST_CASE ("Cue is silent when no track is cued and does not change the other buses", "[core][cue][mix]")
{
    model::Project plain;
    const auto out = mixOnce (plain);
    CHECK (silent (out, kCueLeft));
    CHECK (silent (out, kCueRight));

    // Le même rendu sans bus Cue (hôte qui ne l'active pas : pointeur absent) donne les mêmes autres bus.
    test::MixRunSettings narrow;
    narrow.numChannels = kCueLeft;
    const auto without = mixOnce (plain, narrow);

    for (int c = 0; c < kCueLeft; ++c)
        for (std::int64_t k = 0; k < out.numFrames(); ++k)
            REQUIRE (out.sample (c, k) == without.sample (c, k));
}

TEST_CASE ("Cue pre fader hears a muted track and ignores level, balance and solo", "[core][cue][mix]")
{
    auto project = withMix ({}, 2, { .levelDb = -12.0f, .balance = 0.8f, .mute = true, .cue = true });
    project = withMix (project, 4, { .solo = true });
    const auto out = mixOnce (project);

    CHECK (cueIsSumOf (out, [] (int t) { return t == 2 ? mix::StereoGains { 1.0f, 1.0f } : mix::StereoGains { 0.0f, 0.0f }; }));

    // La piste coupée reste muette partout ailleurs : mix principal et sortie séparée.
    CHECK (silent (out, leftChannelOf (2)));

    for (std::int64_t k = 0; k < out.numFrames(); ++k)
        REQUIRE (out.sample (0, k) == mixInputLeft (4, k)); // le solo de T5 seul dans le mix
}

TEST_CASE ("Cue post fader follows level, balance, mute and solo", "[core][cue][mix]")
{
    model::TrackMix cued { .levelDb = -6.0f, .balance = 0.5f, .cue = true };
    model::Project project;
    project.cuePostFader = true;
    project = withMix (project, 1, cued);
    project = withMix (project, 3, { .levelDb = 3.0f, .cue = true });

    const auto fader = [] (const model::TrackMix& m)
    {
        const auto balance = mix::balanceGains (m.balance);
        const float level = mix::decibelsToGain (m.levelDb);
        return mix::StereoGains { balance.left * level, balance.right * level };
    };

    const auto out = mixOnce (project);
    CHECK (cueIsSumOf (out, [&] (int t) -> mix::StereoGains
    {
        if (t == 1 || t == 3)
            return fader (project.trackMix (t));

        return { 0.0f, 0.0f };
    }));

    // Muette : plus rien dans la Cue après fader. Une autre en solo la coupe aussi.
    auto muted = project;
    muted.setTrackMix (1, { .levelDb = -6.0f, .balance = 0.5f, .mute = true, .cue = true });
    muted.setTrackMix (3, { .solo = true, .cue = true });
    const auto mutedOut = mixOnce (muted);
    CHECK (cueIsSumOf (mutedOut, [] (int t) { return t == 3 ? mix::StereoGains { 1.0f, 1.0f } : mix::StereoGains { 0.0f, 0.0f }; }));
}

TEST_CASE ("Cue level scales the bus and silences it at minimum", "[core][cue][mix]")
{
    model::Project project;
    project = withMix (project, 0, { .cue = true });
    project.setCueLevel (-6.0f);
    const float gain = mix::decibelsToGain (-6.0f);

    CHECK (cueIsSumOf (mixOnce (project), [&] (int t) { return t == 0 ? mix::StereoGains { gain, gain } : mix::StereoGains { 0.0f, 0.0f }; }));

    project.setCueLevel (model::kMixLevelMinDb);
    CHECK (silent (mixOnce (project), kCueLeft));

    // Le niveau Cue ne touche pas le mix principal (ni le master) : mêmes autres bus qu'à 0 dB.
    auto louder = project;
    louder.setCueLevel (0.0f);
    const auto quietOut = mixOnce (project);
    const auto loudOut = mixOnce (louder);

    for (int c = 0; c < kCueLeft; ++c)
        for (std::int64_t k = 0; k < quietOut.numFrames(); ++k)
            REQUIRE (quietOut.sample (c, k) == loudOut.sample (c, k));
}

TEST_CASE ("Cue send does not move the track out of the main mix or its separate output", "[core][cue][mix]")
{
    model::Project cued = withMix ({}, 5, { .cue = true });
    const auto with = mixOnce (cued);
    const auto without = mixOnce ({});

    for (int c = 0; c < kCueLeft; ++c)
        for (std::int64_t k = 0; k < with.numFrames(); ++k)
            REQUIRE (with.sample (c, k) == without.sample (c, k));

    CHECK_FALSE (silent (with, kCueLeft));
}

TEST_CASE ("Cue render does not depend on the block size", "[core][cue][mix]")
{
    auto first = withMix ({}, 1, { .cue = true });
    first = withMix (first, 6, { .levelDb = -4.0f, .cue = true });
    model::Project second = first;
    second.cuePostFader = true;
    second.setCueLevel (-9.0f);
    second.setTrackMix (6, { .levelDb = -4.0f, .mute = true, .cue = true });

    const std::vector<test::MixChange> changes { { 0, first }, { 2048, second } };
    test::MixRunSettings a, b, c;
    a.blockSizes = { 512 };
    b.blockSizes = { 37, 100, 64, 1, 480 };
    c.blockSizes = { 1024, 7 };

    mix::Mixer mixerA, mixerB, mixerC;
    const auto outA = test::runMixer (mixerA, changes, a);
    const auto outB = test::runMixer (mixerB, changes, b);
    const auto outC = test::runMixer (mixerC, changes, c);

    for (std::int64_t k = 0; k < outA.numFrames(); ++k)
        for (const int channel : { kCueLeft, kCueRight })
        {
            REQUIRE (outA.sample (channel, k) == outB.sample (channel, k));
            REQUIRE (outA.sample (channel, k) == outC.sample (channel, k));
        }

    CHECK_FALSE (silent (outA, kCueLeft));
}

TEST_CASE ("Cue is ramped over 20 ms when a track is switched on", "[core][cue][mix]")
{
    model::Project off;
    model::Project on = withMix ({}, 0, { .cue = true });

    mix::Mixer mixer;
    test::MixRunSettings settings;
    settings.frames = 4800;
    const auto out = test::runMixer (mixer, { { 0, off }, { 960, on } }, settings);

    // Avant 960 : rien. Ensuite la rampe monte sur 960 échantillons jusqu'à l'entrée complète.
    for (std::int64_t k = 0; k < 960; ++k)
        REQUIRE (out.sample (kCueLeft, k) == 0.0f);

    CHECK (std::fabs (out.sample (kCueLeft, 1000)) < std::fabs (mixInputLeft (0, 1000)) + 1e-6f);

    for (std::int64_t k = 960 + 960; k < 4800; ++k)
        REQUIRE (out.sample (kCueLeft, k) == mixInputLeft (0, k));
}

TEST_CASE ("Cue mixer does no allocation", "[core][cue][mix]")
{
    mix::Mixer mixer;
    mixer.prepare (48000.0);
    auto loud = withMix ({}, 3, { .cue = true });
    loud.cuePostFader = true;
    const auto quiet = withMix ({}, 3, { .mute = true });

    std::vector<float> storage (static_cast<std::size_t> (kNumOutputChannels) * 512, 0.0f);
    std::vector<float*> channels (kNumOutputChannels);

    for (int c = 0; c < kNumOutputChannels; ++c)
        channels[static_cast<std::size_t> (c)] = storage.data() + static_cast<std::size_t> (c) * 512;

    const render::AudioBlockView view { channels.data(), kNumOutputChannels, 512 };
    std::vector<float> left (512, 0.25f), right (512, -0.25f);

    for (int block = 0; block < 10; ++block)
    {
        test::ScopedAllocationCounter counter;
        mixer.beginBlock (block % 2 == 0 ? loud : quiet, 0u);

        for (int t = 0; t < kNumTracks; ++t)
            mixer.addTrack (t, left.data(), right.data(), 512, view, 0);

        mixer.endBlock (view);
        REQUIRE (counter.allocations() == 0);
    }
}

TEST_CASE ("Cue settings are saved only when set and reloaded", "[core][cue][model]")
{
    const model::Project defaults;
    CHECK_FALSE (defaults.trackMix (0).cue);
    CHECK (defaults.cueLevelDb == 0.0f);
    CHECK_FALSE (defaults.cuePostFader);

    // Aux réglages par défaut, le fichier ne contient rien de nouveau.
    const auto plainBytes = model::saveProject (defaults);
    const std::string plain (plainBytes.begin(), plainBytes.end());
    CHECK (plain.find ("MCUE") == std::string::npos);
    CHECK (plain.find ("CUEL") == std::string::npos);
    CHECK (plain.find ("CUEP") == std::string::npos);

    model::Project project;
    project.setTrackMix (4, { .cue = true });
    project.setTrackMix (9, { .levelDb = -3.0f, .cue = true });
    project.setCueLevel (-7.5f);
    project.cuePostFader = true;

    const auto loaded = model::loadProject (model::saveProject (project));
    REQUIRE (loaded.ok());
    CHECK (loaded.project.trackMix (4).cue);
    CHECK (loaded.project.trackMix (9).cue);
    CHECK (loaded.project.trackMix (9).levelDb == -3.0f);
    CHECK_FALSE (loaded.project.trackMix (0).cue);
    CHECK (loaded.project.cueLevelDb == -7.5f);
    CHECK (loaded.project.cuePostFader);
    CHECK (loaded.project == project);

    project.setCueLevel (std::nanf (""));
    CHECK (project.cueLevelDb == model::kMixLevelMinDb);
}
