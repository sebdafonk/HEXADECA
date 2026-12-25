#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "VoiceTestSupport.h"

#include <decatrack/core/model/ProjectSerializer.h>
#include <decatrack/core/render/SamplerProcessor.h>
#include <decatrack/core/session/ControlMapping.h>
#include <decatrack/core/session/LockEditing.h>
#include <decatrack/core/session/SliceEditing.h>

#include <cmath>

using namespace decatrack;
using namespace decatrack::session;
using model::ParamId;
using model::SampleSetup;

// Slices libres : édition, lecture (inversée, boucle, gain), verrous automatiques, format.
namespace
{
    // Rend une voix sur la rampe (sortie gauche = position / 65536, gain du pan central compris).
    test::StereoOut playSlice (test::VoiceSampleFixture& fixture, const SampleSetup& setup, int slice, bool loop, int total)
    {
        model::TrackSound sound;
        sound.setParam (ParamId::Slice, static_cast<float> (slice + 1));
        sound.setParam (ParamId::Volume, 1.0f);
        sound.setParam (ParamId::Release, 0.0f);
        sound.setParam (ParamId::Loop, loop ? 1.0f : 0.0f);

        auto params = render::SamplerProcessor::noteParams (sound, model::Step {}, 6000.0, setup);
        params.gateSamples = -1;

        voice::SampleVoice voice;
        voice.prepare (48000.0, nullptr);
        REQUIRE (voice.start (*fixture.slots, voice::SourceKind::Flex, 0, params));
        return test::renderVoice (fixture, voice, total, 256);
    }

    float frameAt (const test::StereoOut& out, int i)
    {
        const float centre = voice::constantPowerPan (0.0f).left;
        return out.left[static_cast<std::size_t> (i)] / centre * 65536.0f;
    }
}

TEST_CASE ("Free slices are added, removed and may overlap", "[core][slice][edit]")
{
    SampleSetup setup;
    REQUIRE (addSlice (setup, 0.5f));
    REQUIRE (addSlice (setup, 0.25f)); // jusqu'à la slice suivante
    CHECK (setup.slices == 2);
    CHECK (setup.points[0].end == 0.5f);
    CHECK_FALSE (addSlice (setup, 0.3f)); // déjà dans une slice
    CHECK (sliceAt (setup, 0.1f) == -1);
    CHECK (sliceAt (setup, 0.3f) == 0);

    CHECK (setSliceBounds (setup, 0, 0.6f, 0.9f) == 1); // triées par début, chevauchement permis
    CHECK (setup.points[1].start == 0.6f);
    CHECK (setup.points[0].end == 1.0f);

    REQUIRE (deleteSlice (setup, 0));
    CHECK (setup.slices == 1);
    CHECK (model::sliceIndex (setup, 5.0f) == 0); // une seule slice libre : elle joue
    deleteAllSlices (setup);
    CHECK (setup.isDefault());
}

TEST_CASE ("Editing a grid turns it into free slices", "[core][slice][edit]")
{
    auto setup = model::makeSampleSetup (4, 120.0f);
    CHECK (sliceAt (setup, 0.6f) == 2);
    REQUIRE (toggleSliceReverse (setup, 1));
    CHECK (setup.points.size() == 4);
    CHECK (setup.points[1].reverse);
    CHECK (setup.bpm == 120.0f);

    createSliceGrid (setup, 48);
    CHECK (setup.slices == 48);
    CHECK (setup.points.empty());

    // L'encodeur BPM garde les slices libres ; SLCS les remplace par une grille.
    setup = withFreeSlices (model::makeSampleSetup (3, 0.0f));
    CHECK (knobToSetup (SetupKnob::Bpm, 0.5f, setup).points.size() == 3);
    CHECK (knobToSetup (SetupKnob::Slices, 1.0f, setup).points.empty());
}

TEST_CASE ("Free slices play their own zone, gain, direction and loop point", "[core][slice][voice]")
{
    test::VoiceSampleFixture fixture ("slice_edit_voice", test::makeRamp (2, 48000), 48000);
    SampleSetup setup;
    setup.points = { { 0.25f, 0.5f } }; // trames 12000..24000
    setup = model::normaliseSetup (setup);

    auto out = playSlice (fixture, setup, 0, false, 13000);
    CHECK (frameAt (out, 1000) == Catch::Approx (13000.0f).margin (1.0));
    CHECK (out.left[12500] == 0.0f);

    REQUIRE (toggleSliceReverse (setup, 0));
    out = playSlice (fixture, setup, 0, false, 13000);
    CHECK (frameAt (out, 1000) == Catch::Approx (23999.0f - 1000.0f).margin (1.0));
    REQUIRE (toggleSliceReverse (setup, 0));

    REQUIRE (setSliceGain (setup, 0, 2.0f));
    out = playSlice (fixture, setup, 0, false, 13000);
    CHECK (frameAt (out, 1000) == Catch::Approx (26000.0f).margin (2.0));
    REQUIRE (setSliceGain (setup, 0, 1.0f));

    REQUIRE (setSliceLoop (setup, 0, 0.375f)); // trame 18000
    out = playSlice (fixture, setup, 0, true, 20000);
    CHECK (frameAt (out, 11000) == Catch::Approx (23000.0f).margin (1.0));
    CHECK (frameAt (out, 13000) == Catch::Approx (19000.0f).margin (1.0)); // repris au point de boucle
    CHECK (frameAt (out, 19000) == Catch::Approx (19000.0f).margin (1.0));
}

TEST_CASE ("Slice analysis finds peaks and zero crossings", "[core][slice][analysis]")
{
    render::MultiChannelBuffer audio (1, 1000);

    for (int i = 0; i < 1000; ++i)
        audio.channel (0)[i] = (i / 100 % 2 == 0 ? 0.25f : -0.25f); // carré de période 200

    CHECK (normaliseGain (audio, 0.0f, 0.5f) == 4.0f);
    CHECK (nearestZeroCrossing (audio, 130, 50) == 100);
    CHECK (nearestZeroCrossing (audio, 180, 50) == 200);
    CHECK (nearestZeroCrossing (audio, 150, 10) == 150); // aucun assez près

    auto setup = model::makeSampleSetup (3, 0.0f);
    alignSlicesToZeroCrossings (setup, audio, 50);
    CHECK (setup.points[1].start == Catch::Approx (0.3f));
    CHECK (setup.points[2].start == Catch::Approx (0.7f));
}

TEST_CASE ("Sample trigs get slice locks in order or at random", "[core][slice][edit]")
{
    model::Project project;

    for (const int step : { 0, 3, 6, 9, 12 })
        toggleTrig (project, { 0, 0 }, 0, step);

    CHECK (lockSlicesInOrder (project, { 0, 0 }, 0, 4) == 5);
    CHECK (stepParamValue (project, { 0, 0 }, 0, 9, ParamId::Slice) == 4.0f);
    CHECK (stepParamValue (project, { 0, 0 }, 0, 12, ParamId::Slice) == 1.0f);

    CHECK (lockSlicesRandomly (project, { 0, 0 }, 0, 4, 7u) == 5);

    for (const int step : { 0, 3, 6, 9, 12 })
    {
        const float slice = stepParamValue (project, { 0, 0 }, 0, step, ParamId::Slice);
        CHECK (slice >= 1.0f);
        CHECK (slice <= 4.0f);
    }
}

TEST_CASE ("Free slices survive save and load", "[core][slice][format]")
{
    model::Project project;
    project.setFlexSample (0, "loop.wav");
    project.setStaticSample (5, "long.wav");

    SampleSetup setup;
    setup.bpm = 90.0f;
    setup.points = { { 0.1f, 0.4f, 0.2f, false, 1.5f }, { 0.3f, 0.9f, -1.0f, true, 1.0f } };
    project.setSampleSetup (model::MachineType::Flex, 0, setup);
    project.setSampleSetup (model::MachineType::Static, 5, setup);

    const auto result = model::loadProject (model::saveProject (project));
    REQUIRE (result.ok());
    CHECK (result.project.sampleSetup (model::MachineType::Flex, 0) == model::normaliseSetup (setup));
    CHECK (result.project.sampleSetup (model::MachineType::Static, 5).points.size() == 2);
}
