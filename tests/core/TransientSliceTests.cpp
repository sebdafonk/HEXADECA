#include <catch2/catch_test_macros.hpp>

#include <decatrack/core/model/ProjectSerializer.h>
#include <decatrack/core/sample/SampleOverview.h>
#include <decatrack/core/session/ControlMapping.h>
#include <decatrack/core/session/TransientSlices.h>

#include <cmath>
#include <cstdlib>
#include <vector>

using namespace decatrack;
using namespace decatrack::session;

// Slices placées sur les transitoires (réglage TRES de la page SETUP).
namespace
{
    constexpr double kRate = 48000.0;
    constexpr std::int64_t kHop = 240; // 5 ms à 48 kHz

    std::int64_t at (double seconds) { return static_cast<std::int64_t> (seconds * kRate); }

    // Silence jusqu'à 0.1 s, puis un son tenu d'amplitude 0.1 ; +3 dB à 0.4 s ; +12.6 dB à 0.7 s ;
    // silence après 0.9 s. Stéréo.
    render::MultiChannelBuffer makeSteps()
    {
        render::MultiChannelBuffer audio (2, at (1.0));

        for (std::int64_t f = 0; f < audio.numFrames(); ++f)
        {
            const double t = static_cast<double> (f) / kRate;
            const double amp = t < 0.1 ? 0.0 : t < 0.4 ? 0.1 : t < 0.7 ? 0.141 : t < 0.9 ? 0.6 : 0.0;
            const auto v = static_cast<float> (amp * std::sin (2.0 * 3.14159265358979 * 440.0 * t));
            audio.channel (0)[f] = v;
            audio.channel (1)[f] = v * 0.5f;
        }

        return audio;
    }

    bool near (std::int64_t frame, double seconds, std::int64_t tolerance = 2 * kHop)
    {
        return std::llabs (frame - at (seconds)) <= tolerance;
    }
}

TEST_CASE ("Transient threshold decides which level jumps become slices", "[core][slice][transient]")
{
    const auto audio = makeSteps();

    const auto low = detectTransients (audio, kRate, 2.0f);
    REQUIRE (low.size() == 3);
    CHECK (near (low[0], 0.1, 48)); // depuis le silence : à la milliseconde près
    CHECK (near (low[1], 0.4));
    CHECK (near (low[2], 0.7));

    const auto mid = detectTransients (audio, kRate, 6.0f);
    REQUIRE (mid.size() == 2);
    CHECK (near (mid[0], 0.1, 48));
    CHECK (near (mid[1], 0.7));

    const auto high = detectTransients (audio, kRate, 20.0f);
    REQUIRE (high.size() == 1);
    CHECK (near (high[0], 0.1, 48));

    CHECK (detectTransients (audio, kRate, 0.0f).empty());
    CHECK (detectTransients (render::MultiChannelBuffer (2, at (0.5)), kRate, 6.0f).empty()); // silence
}

TEST_CASE ("Transient slices tile from each attack to the next", "[core][slice][transient]")
{
    const auto audio = makeSteps();
    model::SampleSetup setup = model::makeSampleSetup (16, 120.0f); // grille remplacée, BPM gardé

    REQUIRE (applyTransientSlices (setup, audio, kRate, 2.0f) == 3);
    CHECK (setup.slices == 3);
    CHECK (setup.bpm == 120.0f);
    CHECK (setup.transientDb == 2.0f);
    REQUIRE (setup.points.size() == 3);
    CHECK (setup.points[0].end == setup.points[1].start);
    CHECK (setup.points[1].end == setup.points[2].start);
    CHECK (setup.points[2].end == 1.0f);

    // Seuil plus haut : moins de slices ; OFF : plus aucune.
    CHECK (applyTransientSlices (setup, audio, kRate, 6.0f) == 2);
    CHECK (applyTransientSlices (setup, audio, kRate, 0.0f) == 0);
    CHECK (setup.points.empty());
    CHECK (setup.transientDb == 0.0f);
    CHECK (setup.bpm == 120.0f);
}

TEST_CASE ("Transient detection keeps at most the strongest max slices", "[core][slice][transient]")
{
    // Clics tous les 70 ms pendant 7 s : 100 attaques, de forces croissantes.
    render::MultiChannelBuffer audio (1, at (7.0));
    int clicks = 0;

    for (std::int64_t f = 0; f < audio.numFrames(); f += at (0.07), ++clicks)
        for (std::int64_t k = 0; k < 200 && f + k < audio.numFrames(); ++k)
            audio.channel (0)[f + k] = (k % 2 == 0 ? 1.0f : -1.0f) * (0.05f + 0.009f * static_cast<float> (clicks));

    const auto onsets = detectTransients (audio, kRate, 3.0f);
    REQUIRE (clicks > model::kMaxSlices);
    REQUIRE (onsets.size() == static_cast<std::size_t> (model::kMaxSlices));
    CHECK (onsets.back() > at (6.5)); // les plus forts (les derniers) sont gardés
}

TEST_CASE ("TRES knob maps OFF and the threshold range", "[core][slice][transient][ui]")
{
    CHECK (knobToTransientDb (0.0f) == 0.0f);
    CHECK (knobToTransientDb (0.01f) == 0.0f);
    CHECK (knobToTransientDb (kTransientKnobOff) == model::kMinTransientDb);
    CHECK (knobToTransientDb (1.0f) == model::kMaxTransientDb);
    CHECK (knobToTransientDb (transientDbToKnob (6.0f)) == 6.0f);
    CHECK (formatTransientDb (0.0f) == "OFF");
    CHECK (formatTransientDb (6.0f) == "6.0dB");

    CHECK (pageSetupKnob (kSrcSetupPage, 5) == SetupKnob::Transients);
    CHECK (std::string (pageParamName (kSrcSetupPage, 5)) == "TRES");

    model::SampleSetup setup = model::makeSampleSetup (8, 0.0f);
    const auto turned = knobToSetup (SetupKnob::Transients, 1.0f, setup);
    CHECK (turned.transientDb == model::kMaxTransientDb);
    CHECK (turned.slices == 8); // la détection elle-même : applyTransientSlices
    CHECK (knobToSetup (SetupKnob::Slices, 0.5f, turned).transientDb == 0.0f); // une grille annule TRES
}

TEST_CASE ("TRES threshold survives save and load", "[core][slice][transient][format]")
{
    model::Project project;
    project.setFlexSample (3, "break.wav");

    model::SampleSetup setup;
    setup.transientDb = 7.5f;
    setup.points = { { 0.0f, 0.3f }, { 0.3f, 1.0f } };
    project.setSampleSetup (model::MachineType::Flex, 3, setup);

    const auto result = model::loadProject (model::saveProject (project));
    REQUIRE (result.ok());
    CHECK (result.project.sampleSetup (model::MachineType::Flex, 3) == model::normaliseSetup (setup));
    CHECK (result.project.sampleSetup (model::MachineType::Flex, 3).transientDb == 7.5f);

    model::Project plain; // sans TRES : rien de plus écrit
    plain.setFlexSample (3, "break.wav");
    CHECK (model::saveProject (plain) == model::saveProject (model::loadProject (model::saveProject (plain)).project));
}

TEST_CASE ("Zoomed overview covers only the shown frames", "[core][slice][ui]")
{
    render::MultiChannelBuffer audio (1, 1000);

    for (std::int64_t f = 0; f < 1000; ++f)
        audio.channel (0)[f] = f < 500 ? 0.1f : 0.8f;

    const auto left = sample::computeOverviewRange (audio, 0, 500, 10);
    const auto right = sample::computeOverviewRange (audio, 500, 1000, 10);
    REQUIRE (left.size() == 10);
    CHECK (left.front() == 0.1f);
    CHECK (left.back() == 0.1f);
    CHECK (right.front() == 0.8f);
    CHECK (sample::computeOverviewRange (audio, 900, 5000, 4).back() == 0.8f); // borné au sample
    CHECK (sample::computeOverviewRange (audio, 700, 700, 4).empty());
    CHECK (sample::computeOverview (audio, 10) == sample::computeOverviewRange (audio, 0, 1000, 10));
}
