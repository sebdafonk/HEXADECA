#include <catch2/catch_test_macros.hpp>

#include "LiveTestSupport.h"

#include <decatrack/core/model/ProjectSerializer.h>

#include <algorithm>
#include <cmath>
#include <vector>

// Volume des entrees, seconde entree du Thru et ecoute directe (2026-12-19).
using namespace decatrack;
using model::InputSource;
using model::MachineType;
using model::ParamId;

namespace
{
    // A 0.5, B -0.5, C 0.25, D -0.125.
    render::MultiChannelBuffer makeInput()
    {
        render::MultiChannelBuffer buffer (kNumInputChannels, 48000);
        const float values[] = { 0.5f, -0.5f, 0.25f, -0.125f };

        for (int c = 0; c < kNumInputChannels; ++c)
            std::fill (buffer.channel (c), buffer.channel (c) + 48000, values[c]);

        return buffer;
    }

    model::Project thruProject()
    {
        model::Project project;
        project.editPart (0, 0).track (0).machine = MachineType::Thru;
        return project;
    }

    render::MultiChannelBuffer renderMix (const model::Project& project, std::vector<int> blocks = { 512 })
    {
        test::VoiceSampleFixture fixture ("input_mix", test::makeConstant (1, 1000, 0.25f), 48000);
        test::LiveScript script;
        script.input = makeInput();
        return test::renderLive (project, fixture, script, std::move (blocks), 0.5);
    }

    constexpr std::int64_t kFrame = 10000;
}

TEST_CASE ("Input volume is 0 dB in the middle, +12 dB at the top and silent at the bottom", "[core][input]")
{
    CHECK (model::inputGainFromUnit (0.5f) == 1.0f);
    CHECK (model::inputGainFromUnit (1.0f) == model::kInputGainMax);
    CHECK (model::inputGainFromUnit (0.0f) == 0.0f);
    CHECK (model::inputGainFromUnit (-1.0f) == 0.0f);
    CHECK (model::inputGainFromUnit (7.0f) == model::kInputGainMax);
    CHECK (model::inputGainFromUnit (0.25f) == 0.25f); // courbe carree : 0.25 d'unite = 0.25 de gain
    CHECK (std::abs (20.0 * std::log10 (model::kInputGainMax) - 12.0) < 0.001);
}

TEST_CASE ("A Thru track has a volume and a second input", "[core][input][machine]")
{
    SECTION ("Defaults leave the signal as it was")
    {
        const auto out = renderMix (thruProject());
        CHECK (out.channel (0)[kFrame] == 0.5f);
        CHECK (out.channel (1)[kFrame] == -0.5f);
    }

    SECTION ("The volume of the first input")
    {
        auto project = thruProject();
        project.editPart (0, 0).track (0).setParam (ParamId::InGain, 1.0f);
        const auto loud = renderMix (project);
        CHECK (loud.channel (0)[kFrame] == 0.5f * model::kInputGainMax);

        project.editPart (0, 0).track (0).setParam (ParamId::InGain, 0.0f);
        const auto mute = renderMix (project);
        CHECK (mute.channel (0)[kFrame] == 0.0f);
    }

    SECTION ("A second input is added with its own volume")
    {
        auto project = thruProject();
        auto& sound = project.editPart (0, 0).track (0);
        sound.setParam (ParamId::InSource, static_cast<float> (InputSource::Stereo));
        sound.setParam (ParamId::InSource2, static_cast<float> (InputSource::StereoCD));
        const auto both = renderMix (project);
        CHECK (both.channel (0)[kFrame] == 0.5f + 0.25f);
        CHECK (both.channel (1)[kFrame] == -0.5f - 0.125f);

        sound.setParam (ParamId::InGain2, 0.25f); // gain 0.25
        const auto quiet = renderMix (project);
        CHECK (quiet.channel (0)[kFrame] == 0.5f + 0.25f * 0.25f);

        sound.setParam (ParamId::InSource, static_cast<float> (InputSource::None)); // seule la seconde
        const auto only = renderMix (project);
        CHECK (only.channel (0)[kFrame] == 0.25f * 0.25f);
    }

    SECTION ("A second input of the same pair also works")
    {
        auto project = thruProject();
        auto& sound = project.editPart (0, 0).track (0);
        sound.setParam (ParamId::InSource, static_cast<float> (InputSource::A));
        sound.setParam (ParamId::InSource2, static_cast<float> (InputSource::B));
        const auto out = renderMix (project);
        CHECK (out.channel (0)[kFrame] == 0.5f - 0.5f);
    }
}

TEST_CASE ("The Thru volume and second input do not depend on the block size", "[core][input][machine]")
{
    auto project = thruProject();
    auto& sound = project.editPart (0, 0).track (0);
    sound.setParam (ParamId::InSource2, static_cast<float> (InputSource::StereoCD));
    sound.setParam (ParamId::InGain, 0.8f);
    sound.setParam (ParamId::InGain2, 0.3f);

    test::VoiceSampleFixture fixture ("input_mix_blocks", test::makeConstant (1, 1000, 0.25f), 48000);
    test::LiveScript script;
    script.input = test::makeInputNoise (48000);
    const auto whole = test::renderLive (project, fixture, script, { 512 }, 0.5);
    const auto odd = test::renderLive (project, fixture, script, { 77, 301, 1024 }, 0.5);

    for (std::int64_t i = 0; i < 24000; ++i)
    {
        REQUIRE (whole.channel (0)[i] == odd.channel (0)[i]);
        REQUIRE (whole.channel (1)[i] == odd.channel (1)[i]);
    }
}

TEST_CASE ("The input volume of the project applies before the Thru machine", "[core][input]")
{
    auto project = thruProject();
    project.setInputGain (0, 1.0f);
    project.setInputGain (1, 0.25f);
    const auto ab = renderMix (project);
    CHECK (ab.channel (0)[kFrame] == 0.5f * model::kInputGainMax);
    CHECK (ab.channel (1)[kFrame] == -0.5f * model::kInputGainMax);

    project.editPart (0, 0).track (0).setParam (ParamId::InSource, static_cast<float> (InputSource::StereoCD));
    const auto cd = renderMix (project);
    CHECK (cd.channel (0)[kFrame] == 0.25f * 0.25f);
}

TEST_CASE ("Direct monitoring adds the inputs to the main mix", "[core][input]")
{
    model::Project project; // aucune piste ne sonne

    SECTION ("Off by default")
    {
        const auto out = renderMix (project);
        CHECK (out.channel (0)[kFrame] == 0.0f);
    }

    SECTION ("A B and C D separately")
    {
        project.setInputDirect (0, 1.0f);
        const auto ab = renderMix (project);
        CHECK (ab.channel (0)[kFrame] == 0.5f);
        CHECK (ab.channel (1)[kFrame] == -0.5f);

        project.setInputDirect (0, 0.0f);
        project.setInputDirect (1, 1.0f);
        const auto cd = renderMix (project);
        CHECK (cd.channel (0)[kFrame] == 0.25f);
        CHECK (cd.channel (1)[kFrame] == -0.125f);
    }

    SECTION ("The input volume applies to it, and the master level too")
    {
        project.setInputDirect (0, 1.0f);
        project.setInputGain (0, 1.0f);
        project.setMasterLevel (-6.0f);
        const auto out = renderMix (project);
        const float master = out.channel (0)[kFrame] / (0.5f * model::kInputGainMax);
        CHECK (master > 0.49f);
        CHECK (master < 0.51f);
    }

    SECTION ("Independent of the block size")
    {
        project.setInputDirect (0, 0.7f);
        project.setInputDirect (1, 0.4f);
        const auto whole = renderMix (project, { 512 });
        const auto odd = renderMix (project, { 77, 301, 1024 });

        for (std::int64_t i = 0; i < 24000; ++i)
            REQUIRE (whole.channel (0)[i] == odd.channel (0)[i]);
    }
}

TEST_CASE ("Input volume and direct monitoring are saved", "[core][input][model]")
{
    model::Project project;
    project.setInputGain (0, 0.75f);
    project.setInputGain (1, 0.25f);
    project.setInputDirect (1, 0.5f);

    const auto loaded = model::loadProject (model::saveProject (project));
    REQUIRE (loaded.ok());
    CHECK (loaded.project.inputGain[0] == 0.75f);
    CHECK (loaded.project.inputGain[1] == 0.25f);
    CHECK (loaded.project.inputDirect[0] == 0.0f);
    CHECK (loaded.project.inputDirect[1] == 0.5f);

    // Aux reglages par defaut : rien n'est ecrit.
    CHECK (model::saveProject (model::Project()).size() == model::saveProject (model::Project()).size());
    model::Project other;
    other.setInputGain (0, 0.5f);
    CHECK (model::saveProject (other) == model::saveProject (model::Project()));
}
