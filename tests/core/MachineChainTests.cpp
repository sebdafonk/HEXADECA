#include <catch2/catch_test_macros.hpp>

#include "LiveTestSupport.h"

#include <cmath>

// Machines sans sample et banks, patterns, chaînes (modules 2.8 et 2.10).
using namespace decatrack;
using live::LooperCommand;
using model::MachineType;
using model::ParamId;
using test::LiveScript;
using test::renderLive;

namespace
{
    constexpr std::int64_t kStep = 6000; // 48 kHz, 120 BPM

    model::TrackSound& soundOf (model::Project& project, int part, int track) { return project.editPart (0, part).track (track); }

    // Chaîne A01 (16 pas, part 1), A02 (longueur et part données).
    model::Project makeChain (int secondLength, int secondPart)
    {
        model::Project project;
        project.editPattern (0, 0).setLength (16);
        auto& second = project.editPattern (0, 1);
        second.setLength (secondLength);
        second.setPartIndex (secondPart);

        model::PatternSelection selection;
        selection.chain = { model::patternId (0, 0), model::patternId (0, 1) };
        project.setSelection (selection);
        return project;
    }

    // Plus grand écart entre deux échantillons voisins de la sortie principale gauche.
    float largestStep (const render::MultiChannelBuffer& out, std::int64_t from, std::int64_t to)
    {
        float largest = 0.0f;

        for (auto i = from + 1; i < to; ++i)
            largest = std::max (largest, std::fabs (out.channel (0)[i] - out.channel (0)[i - 1]));

        return largest;
    }
}

TEST_CASE ("A PTN loop starts and ends on pattern starts of a chain", "[core][machines][looper]")
{
    test::VoiceSampleFixture fixture ("chain_loop", test::makeConstant (1, 1000, 0.25f), 48000);
    auto project = makeChain (12, 0); // A01 : [0, 96000), A02 : [96000, 168000), puis A01 : [168000, 264000)...
    soundOf (project, 0, 0).machine = MachineType::Pickup;
    soundOf (project, 0, 0).setParam (ParamId::LoopMonitor, 2.0f); // OFF : on n'entend que la boucle
    soundOf (project, 0, 0).setParam (ParamId::RecLength, 0.0f);   // MAX : la touche décide

    for (const std::int64_t end : { 264000, 336000 }) // un pattern, puis deux de longueurs différentes
    {
        LiveScript script;
        script.input = test::makeInputNoise (end);
        script.presses = { { 100000, LooperCommand::Record },          // pendant A02 : au prochain pattern
                           { end - 64000, LooperCommand::Stop } };     // fin au prochain pattern
        const auto length = end - 168000;
        const auto out = renderLive (project, fixture, script, { 512 }, static_cast<double> (end + length) / 48000.0);

        CHECK (out.channel (0)[end - 100] == 0.0f);
        std::int64_t wrong = 0;

        for (std::int64_t k = 96; k < length; ++k)
            wrong += out.channel (0)[end + k] == script.input.channel (0)[168000 + k] ? 0 : 1;

        CHECK (wrong == 0);
    }
}

TEST_CASE ("Starting inside a chain uses the machines of the pattern being played", "[core][machines]")
{
    test::VoiceSampleFixture fixture ("chain_start", test::makeConstant (1, 1000, 0.25f), 48000);
    auto project = makeChain (16, 1);
    soundOf (project, 1, 0).machine = MachineType::Thru; // A02 seulement

    rt::SnapshotExchange<model::Project> projects;
    projects.publish (std::make_unique<model::Project> (project));
    render::SamplerProcessor sampler (projects, fixture.manager);
    sampler.prepare (48000.0, 512, kNumOutputChannels);

    Transport transport;
    transport.prepare (48000.0);

    render::MultiChannelBuffer out (kNumTrackBusChannels, 512), in (kNumInputChannels, 512);
    std::vector<float*> outputs, inputs;

    for (int c = 0; c < kNumTrackBusChannels; ++c)
        outputs.push_back (out.channel (c));

    for (int c = 0; c < kNumInputChannels; ++c)
    {
        std::fill (in.channel (c), in.channel (c) + 512, 0.5f);
        inputs.push_back (in.channel (c));
    }

    // Trois départs au milieu de A02 (noires 5.01 : entre deux pas), le premier après prepare,
    // puis deux sauts de l'hôte comme une boucle du DAW.
    for (const double start : { 5.01, 6.01, 5.01 })
    {
        HostPosition host;
        host.isPlaying = true;
        host.bpm = 120.0;
        host.hasPpq = true;
        host.ppqPosition = start;

        const render::AudioBlockView view { outputs.data(), kNumTrackBusChannels, 512 };
        view.clear();
        transport.beginBlock (&host, 512);
        sampler.setInput ({ inputs.data(), kNumInputChannels, 512 });
        sampler.process (transport, view);

        CHECK (out.channel (0)[0] == 0.5f); // Thru de A02 dès le premier échantillon
        CHECK (out.channel (0)[511] == 0.5f);
    }
}

TEST_CASE ("A pattern change between two live machines does not click", "[core][machines]")
{
    test::VoiceSampleFixture fixture ("chain_click", test::makeConstant (1, 1000, 0.25f), 48000);
    LiveScript script;
    script.input = test::makeConstant (kNumInputChannels, 192000, 0.5f);

    for (const auto second : { MachineType::Neighbor, MachineType::Pickup })
    {
        auto project = makeChain (16, 1);
        soundOf (project, 0, 1).machine = MachineType::Thru;
        soundOf (project, 1, 1).machine = second;
        soundOf (project, 1, 1).setParam (ParamId::LoopMonitor, 2.0f); // OFF : silence après Thru

        const auto out = renderLive (project, fixture, script, { 512 }, 4.0);
        CHECK (out.channel (0)[50000] == 0.5f);
        CHECK (out.channel (0)[140000] == 0.0f);
        CHECK (largestStep (out, 0, 192000) < 0.02f);
    }
}

TEST_CASE ("Changing the Thru input does not click", "[core][machines]")
{
    test::VoiceSampleFixture fixture ("input_click", test::makeConstant (1, 1000, 0.25f), 48000);
    model::Project project;
    soundOf (project, 0, 0).machine = MachineType::Thru;
    soundOf (project, 0, 0).setParam (ParamId::InSource, 1.0f); // A
    auto& pattern = project.editPattern (0, 0);
    pattern.step (0, 4).trig = model::TrigType::Lock;
    pattern.step (0, 4).setLock (ParamId::InSource, 2.0f); // B au pas 5

    LiveScript script;
    script.input = test::makeConstant (kNumInputChannels, 48000, 0.5f);
    std::fill (script.input.channel (1), script.input.channel (1) + 48000, -0.5f);

    const auto out = renderLive (project, fixture, script, { 500 }, 1.0);
    CHECK (out.channel (0)[0] == 0.5f);
    CHECK (out.channel (0)[4 * kStep + 500] == -0.5f);
    CHECK (largestStep (out, 0, 48000) < 0.02f);
}
