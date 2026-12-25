#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "LiveTestSupport.h"
#include "SamplerTestSupport.h"

#include <decatrack/core/render/RenderCompare.h>
#include <decatrack/core/session/SceneEditing.h>

// Machines Thru et Neighbor dans le moteur (module 2.10) ; Pickup : LooperRenderTests.cpp.
using namespace decatrack;
using Catch::Approx;
using model::MachineType;
using model::ParamId;
using test::LiveScript;
using test::renderLive;

namespace
{
    constexpr std::int64_t kStep = 6000; // 48 kHz, 120 BPM

    model::TrackSound& soundOf (model::Project& project, int track) { return project.editPart (0, 0).track (track); }

    void setMachine (model::Project& project, int track, MachineType machine) { soundOf (project, track).machine = machine; }

    void addTrig (model::Project& project, int track, int step, model::TrigType type = model::TrigType::Sample)
    {
        project.editPattern (0, 0).step (track, step).trig = type;
    }

    // Piste 0 sur le slot Flex 0, note tenue, trig au pas 0.
    model::Project makeFlexProject()
    {
        model::Project project;
        auto& sound = soundOf (project, 0);
        sound.sampleSlot = 0;
        sound.setParam (ParamId::Gate, 64.0f);
        addTrig (project, 0, 0);
        return project;
    }

    LiveScript withInput (std::int64_t frames)
    {
        LiveScript script;
        script.input = test::makeInputNoise (frames);
        return script;
    }

    float mainLeft (const render::MultiChannelBuffer& out, std::int64_t frame) { return out.channel (0)[frame]; }
    float mainRight (const render::MultiChannelBuffer& out, std::int64_t frame) { return out.channel (1)[frame]; }

    bool mainSilent (const render::MultiChannelBuffer& out, std::int64_t from, std::int64_t to)
    {
        for (auto i = from; i < to; ++i)
            if (mainLeft (out, i) != 0.0f || mainRight (out, i) != 0.0f)
                return false;

        return true;
    }

    // La sortie principale vaut-elle gain x entrée sur [from, to) ?
    bool follows (const render::MultiChannelBuffer& out, const render::MultiChannelBuffer& input,
                  std::int64_t from, std::int64_t to, float gainLeft = 1.0f, float gainRight = 1.0f)
    {
        for (auto i = from; i < to; ++i)
            if (mainLeft (out, i) != input.channel (0)[i] * gainLeft || mainRight (out, i) != input.channel (1)[i] * gainRight)
                return false;

        return true;
    }
}

TEST_CASE ("Audio input leaves a Flex project unchanged", "[core][machines]")
{
    test::VoiceSampleFixture fixture ("machine_flex", test::makeConstant (1, 48000, 0.25f), 48000);
    const auto project = makeFlexProject();
    const auto plain = test::renderSamplerProject (project, fixture, { 512 }, 0.5);
    const auto connected = renderLive (project, fixture, withInput (24000), { 512 }, 0.5);
    CHECK (render::compareRenders (plain, connected).identical);
}

TEST_CASE ("Thru without sample trig passes the input bit for bit", "[core][machines]")
{
    test::VoiceSampleFixture fixture ("machine_thru", test::makeConstant (1, 1000, 0.25f), 48000);
    model::Project project;
    setMachine (project, 0, MachineType::Thru);
    const auto script = withInput (48000);

    const auto out = renderLive (project, fixture, script, { 512 }, 1.0);
    CHECK (follows (out, script.input, 0, 48000));

    // La sortie séparée de la piste le reçoit aussi (standalone : Auto = mix et séparée).
    CHECK (out.channel (2)[100] == script.input.channel (0)[100]);
}

TEST_CASE ("Thru reads input A or B on both sides", "[core][machines]")
{
    test::VoiceSampleFixture fixture ("machine_select", test::makeConstant (1, 1000, 0.25f), 48000);
    const auto script = withInput (4000);

    for (const int source : { 1, 2 })
    {
        model::Project project;
        setMachine (project, 0, MachineType::Thru);
        soundOf (project, 0).setParam (ParamId::InSource, static_cast<float> (source));
        const auto out = renderLive (project, fixture, script, { 512 }, 4000.0 / 48000.0);
        CHECK (mainLeft (out, 1234) == script.input.channel (source - 1)[1234]);
        CHECK (mainRight (out, 1234) == script.input.channel (source - 1)[1234]);
    }
}

TEST_CASE ("Thru volume and pan are unity at default and balance the sides", "[core][machines]")
{
    test::VoiceSampleFixture fixture ("machine_levels", test::makeConstant (1, 1000, 0.25f), 48000);
    model::Project project;
    setMachine (project, 0, MachineType::Thru);
    soundOf (project, 0).setParam (ParamId::Volume, 0.4f);
    soundOf (project, 0).setParam (ParamId::Pan, 1.0f);
    const auto script = withInput (4000);
    const auto out = renderLive (project, fixture, script, { 512 }, 4000.0 / 48000.0);
    CHECK (mainLeft (out, 2000) == 0.0f);
    CHECK (mainRight (out, 2000) == Approx (script.input.channel (1)[2000] * 0.5f));
}

TEST_CASE ("Thru with sample trigs opens for the gate only", "[core][machines]")
{
    test::VoiceSampleFixture fixture ("machine_gate", test::makeConstant (1, 1000, 0.25f), 48000);
    model::Project project;
    setMachine (project, 0, MachineType::Thru);
    soundOf (project, 0).setParam (ParamId::Gate, 2.0f);
    soundOf (project, 0).setParam (ParamId::Release, 0.0f);
    addTrig (project, 0, 4);
    const auto script = withInput (16 * kStep);
    const auto out = renderLive (project, fixture, script, { 512 }, 2.0);

    CHECK (mainSilent (out, 0, 4 * kStep));
    CHECK (follows (out, script.input, 4 * kStep + 200, 6 * kStep));
    CHECK (mainSilent (out, 6 * kStep + 200, 16 * kStep));
}

TEST_CASE ("Lock trigs apply to an always open Thru and replace each other", "[core][machines]")
{
    test::VoiceSampleFixture fixture ("machine_locks", test::makeConstant (1, 1000, 0.25f), 48000);
    model::Project project;
    setMachine (project, 0, MachineType::Thru);
    addTrig (project, 0, 4, model::TrigType::Lock);
    project.editPattern (0, 0).step (0, 4).setLock (ParamId::Volume, 0.0f);
    addTrig (project, 0, 8, model::TrigType::Lock);
    const auto script = withInput (16 * kStep);
    const auto out = renderLive (project, fixture, script, { 512 }, 2.0);

    CHECK (follows (out, script.input, 0, 4 * kStep));
    CHECK (mainSilent (out, 4 * kStep + 200, 8 * kStep));
    CHECK (follows (out, script.input, 8 * kStep + 200, 16 * kStep)); // trig Lock sans p-lock : la part
}

TEST_CASE ("Scenes and crossfader act on a Thru without any trig", "[core][machines][scenes]")
{
    test::VoiceSampleFixture fixture ("machine_scene", test::makeConstant (1, 1000, 0.25f), 48000);
    model::Project project;
    setMachine (project, 0, MachineType::Thru);
    session::setSceneLock (project, 0, 0, session::sideScene (project, 0, 0, model::kSceneSideB), 0, ParamId::Volume, 0.0f);
    auto script = withInput (48000);
    script.fader = { { 12000, 1.0f }, { 24000, 0.0f } };
    const auto out = renderLive (project, fixture, script, { 512 }, 1.0);

    CHECK (follows (out, script.input, 0, 12000));
    CHECK (mainSilent (out, 15000, 24000));
    CHECK (follows (out, script.input, 27000, 48000));
}

TEST_CASE ("A Neighbor takes the previous track out of the mix and passes it on", "[core][machines]")
{
    test::VoiceSampleFixture fixture ("machine_chain", test::makeInputNoise (48000, 5u), 48000);
    auto project = makeFlexProject();
    const auto alone = test::renderSamplerProject (project, fixture, { 512 }, 0.5);
    setMachine (project, 1, MachineType::Neighbor);
    const auto chained = test::renderSamplerProject (project, fixture, { 512 }, 0.5);

    // Neutre, la voisine rend exactement la piste, une seule fois dans le mix.
    for (int c = 0; c < 2; ++c)
        for (std::int64_t i = 0; i < 24000; ++i)
            REQUIRE (chained.channel (c)[i] == alone.channel (c)[i]);

    CHECK (chained.channel (2)[5000] == alone.channel (2)[5000]); // sortie séparée de T1 gardée
    CHECK (chained.channel (4)[5000] == alone.channel (0)[5000]); // et celle de T2 porte le signal

    // Le niveau de la source règle l'envoi, celui de la voisine la sortie.
    auto quiet = project;
    auto mix = quiet.trackMix (1);
    mix.mute = true;
    quiet.setTrackMix (1, mix);
    CHECK (mainSilent (test::renderSamplerProject (quiet, fixture, { 512 }, 0.5), 0, 24000));
    mix.mute = false;
    quiet.setTrackMix (1, mix);
    mix = quiet.trackMix (0);
    mix.mute = true;
    quiet.setTrackMix (0, mix);
    CHECK (mainSilent (test::renderSamplerProject (quiet, fixture, { 512 }, 0.5), 0, 24000));

    // Solo sur la source ou sur la voisine : on entend la chaîne ; sur une autre piste : rien.
    for (const int solo : { 0, 1, 2 })
    {
        auto soloed = project;
        mix = soloed.trackMix (solo);
        mix.solo = true;
        soloed.setTrackMix (solo, mix);
        const auto out = test::renderSamplerProject (soloed, fixture, { 512 }, 0.5);
        CHECK (mainSilent (out, 0, 24000) == (solo == 2));
    }
}

TEST_CASE ("A Neighbor processes the chain with its own filter and effects", "[core][machines]")
{
    test::VoiceSampleFixture fixture ("machine_chain_fx", test::makeInputNoise (48000, 6u), 48000);

    // Deux voisines derrière un Thru : T1 -> T2 -> T3.
    model::Project chain;
    setMachine (chain, 0, MachineType::Thru);
    setMachine (chain, 1, MachineType::Neighbor);
    setMachine (chain, 2, MachineType::Neighbor);
    soundOf (chain, 2).setParam (ParamId::FilterType, 1.0f);
    soundOf (chain, 2).setParam (ParamId::FilterFreq, 500.0f);

    // Même filtre directement sur le Thru.
    model::Project direct;
    setMachine (direct, 0, MachineType::Thru);
    soundOf (direct, 0).setParam (ParamId::FilterType, 1.0f);
    soundOf (direct, 0).setParam (ParamId::FilterFreq, 500.0f);

    const auto script = withInput (24000);
    const auto a = renderLive (chain, fixture, script, { 512 }, 0.5);
    const auto b = renderLive (direct, fixture, script, { 512 }, 0.5);

    for (std::int64_t i = 0; i < 24000; ++i)
        REQUIRE (mainLeft (a, i) == mainLeft (b, i));

    // Une voisine en T1 n'a rien à traiter.
    model::Project first;
    setMachine (first, 0, MachineType::Neighbor);
    CHECK (mainSilent (renderLive (first, fixture, script, { 512 }, 0.5), 0, 24000));
}

TEST_CASE ("Changing machines while playing fades without step", "[core][machines]")
{
    test::VoiceSampleFixture fixture ("machine_switch", test::makeConstant (1, 1000, 0.25f), 48000);
    model::Project flex;
    auto thru = flex;
    setMachine (thru, 0, MachineType::Thru);

    LiveScript script;
    script.input = test::makeConstant (2, 48000, 0.5f);
    script.edits = { { 12000, thru }, { 24000, flex } };
    const auto out = renderLive (flex, fixture, script, { 500 }, 1.0);

    CHECK (mainSilent (out, 0, 12000));
    CHECK (mainLeft (out, 20000) == 0.5f);
    CHECK (mainSilent (out, 25000, 48000));

    for (std::int64_t i = 1; i < 48000; ++i)
        REQUIRE (std::fabs (mainLeft (out, i) - mainLeft (out, i - 1)) < 0.01f);
}
