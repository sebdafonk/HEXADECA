#include <catch2/catch_test_macros.hpp>

#include "LiveTestSupport.h"

#include <decatrack/core/live/Recorder.h>

#include <algorithm>
#include <vector>

// Entrees C et D (2026-12-18) : second bus d'entree stereo, lu comme A et B.
using namespace decatrack;
using model::InputSource;
using model::MachineType;
using model::ParamId;

namespace
{
    // A 0.5, B -0.5, C 0.25, D -0.125 : chaque entree reconnaissable.
    render::MultiChannelBuffer makeInput (int channels)
    {
        render::MultiChannelBuffer buffer (channels, 48000);
        const float values[] = { 0.5f, -0.5f, 0.25f, -0.125f };

        for (int c = 0; c < channels; ++c)
            std::fill (buffer.channel (c), buffer.channel (c) + 48000, values[c]);

        return buffer;
    }

    render::MultiChannelBuffer renderThru (InputSource source, int inputChannels)
    {
        test::VoiceSampleFixture fixture ("input_cd", test::makeConstant (1, 1000, 0.25f), 48000);
        model::Project project;
        project.editPart (0, 0).track (0).machine = MachineType::Thru;
        project.editPart (0, 0).track (0).setParam (ParamId::InSource, static_cast<float> (source));
        test::LiveScript script;
        script.input = makeInput (inputChannels);
        return test::renderLive (project, fixture, script, { 512 }, 0.5);
    }

    struct Pair
    {
        float left, right;
    };

    Pair mainAt (const render::MultiChannelBuffer& out, std::int64_t frame = 10000)
    {
        return { out.channel (0)[frame], out.channel (1)[frame] };
    }
}

TEST_CASE ("Input channels are two pairs A B and C D", "[core][input]")
{
    CHECK (kNumInputPairs == 2);
    CHECK (kNumInputChannels == 4);

    CHECK (model::inputPair (InputSource::Stereo) == 0);
    CHECK (model::inputPair (InputSource::Sum) == 0);
    CHECK (model::inputPair (InputSource::None) == 0);
    CHECK (model::inputPair (InputSource::StereoCD) == 1);
    CHECK (model::inputPair (InputSource::C) == 1);
    CHECK (model::inputPair (InputSource::D) == 1);
    CHECK (model::inputPair (InputSource::SumCD) == 1);

    CHECK (model::pairForm (InputSource::StereoCD) == InputSource::Stereo);
    CHECK (model::pairForm (InputSource::C) == InputSource::A);
    CHECK (model::pairForm (InputSource::D) == InputSource::B);
    CHECK (model::pairForm (InputSource::SumCD) == InputSource::Sum);
    CHECK (model::pairForm (InputSource::B) == InputSource::B);

    // Valeurs ecrites dans les fichiers : A, B d'abord, ne pas renumeroter.
    CHECK (static_cast<int> (InputSource::None) == 4);
    CHECK (static_cast<int> (InputSource::StereoCD) == 5);
}

TEST_CASE ("A Thru track reads input C and D", "[core][input]")
{
    SECTION ("A and B stay as before")
    {
        const auto ab = mainAt (renderThru (InputSource::Stereo, kNumInputChannels));
        CHECK (ab.left == 0.5f);
        CHECK (ab.right == -0.5f);
    }

    SECTION ("C D stereo, C and D alone, and their sum")
    {
        const auto cd = mainAt (renderThru (InputSource::StereoCD, kNumInputChannels));
        CHECK (cd.left == 0.25f);
        CHECK (cd.right == -0.125f);

        const auto c = mainAt (renderThru (InputSource::C, kNumInputChannels));
        CHECK (c.left == 0.25f);
        CHECK (c.right == 0.25f);

        const auto d = mainAt (renderThru (InputSource::D, kNumInputChannels));
        CHECK (d.left == -0.125f);
        CHECK (d.right == -0.125f);

        const auto sum = mainAt (renderThru (InputSource::SumCD, kNumInputChannels));
        CHECK (sum.left == 0.125f);
        CHECK (sum.right == 0.125f);
    }

    SECTION ("Without the C D bus the inputs are silent and A B still work")
    {
        const auto cd = mainAt (renderThru (InputSource::StereoCD, kChannelsPerBus));
        CHECK (cd.left == 0.0f);
        CHECK (cd.right == 0.0f);

        const auto ab = mainAt (renderThru (InputSource::Stereo, kChannelsPerBus));
        CHECK (ab.left == 0.5f);
        CHECK (ab.right == -0.5f);
    }
}

TEST_CASE ("A recorder writes input C or D", "[core][input][recorder]")
{
    constexpr std::int64_t kCapacity = 1000;
    std::vector<float> buffer (2 * kCapacity, 0.0f);
    std::vector<float> a (2000, 0.5f), b (2000, -0.5f), c (2000, 0.25f), d (2000, -0.125f);

    live::Recorder recorder;
    recorder.setBuffer (buffer.data(), kCapacity);
    recorder.prepare (48000.0);
    recorder.start (InputSource::StereoCD, 500);
    recorder.process (0, a.data(), b.data(), 700, nullptr, nullptr, c.data(), d.data());

    CHECK (buffer[200] == 0.25f);
    CHECK (buffer[static_cast<std::size_t> (kCapacity + 200)] == -0.125f);

    // Sans le bus C D : silence, jamais A B.
    std::fill (buffer.begin(), buffer.end(), 0.0f);
    recorder.start (InputSource::C, 500);
    recorder.process (0, a.data(), b.data(), 700);
    CHECK (buffer[200] == 0.0f);
}

TEST_CASE ("C and D rendering is independent of the block size", "[core][input]")
{
    test::VoiceSampleFixture fixture ("input_cd_blocks", test::makeConstant (1, 1000, 0.25f), 48000);
    model::Project project;
    auto& sound = project.editPart (0, 0).track (0);
    sound.machine = MachineType::Thru;
    sound.setParam (ParamId::InSource, static_cast<float> (InputSource::StereoCD));
    test::LiveScript script;
    script.input = test::makeInputNoise (48000);

    const auto whole = test::renderLive (project, fixture, script, { 512 }, 0.5);
    const auto odd = test::renderLive (project, fixture, script, { 77, 301, 1024 }, 0.5);

    for (std::int64_t i = 0; i < 24000; ++i)
        REQUIRE (whole.channel (0)[i] == odd.channel (0)[i]);

    // Le noyau suit les memes valeurs que les canaux C et D de l'entree.
    CHECK (whole.channel (0)[5000] == script.input.channel (2)[5000]);
    CHECK (whole.channel (1)[5000] == script.input.channel (3)[5000]);
}
