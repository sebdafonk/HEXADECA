#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "AllocationTracker.h"
#include "SamplerTestSupport.h"
#include "VoiceTestSupport.h"
#include "ReferenceFingerprint.h"

#include <decatrack/core/fx/TrackFx.h>
#include <decatrack/core/model/ProjectSerializer.h>
#include <decatrack/core/render/RenderCompare.h>
#include <decatrack/core/serial/ByteStream.h>
#include <decatrack/core/session/ControlMapping.h>

#include <cmath>
#include <cstring>
#include <memory>

using namespace decatrack;
using model::ParamId;
using namespace decatrack::session;

namespace
{
    constexpr int kStep = 6000; // 48 kHz, 120 BPM

    int leftOf (int track) { return trackOutputBus (track) * kChannelsPerBus; }

    // Bruit blanc déterministe (sample mono).
    render::MultiChannelBuffer makeNoise (std::int64_t frames)
    {
        render::MultiChannelBuffer buffer (1, frames);
        std::uint32_t seed = 1u;

        for (std::int64_t k = 0; k < frames; ++k)
        {
            seed = seed * 1664525u + 1013904223u;
            buffer.channel (0)[k] = static_cast<float> (static_cast<double> (seed >> 8) / 16777216.0 - 0.5);
        }

        return buffer;
    }

    // T1 sur le slot Flex 0 : trigs Sample aux pas 0 et 4, Gate 2 pas ; passe-bas résonant avec
    // enveloppe ; un trig Lock au pas 1 ouvre la coupure.
    model::Project makeFilterProject()
    {
        model::Project project;
        auto& sound = project.editPart (0, project.pattern (0, 0).partIndex).track (0);
        sound.machine = model::MachineType::Flex;
        sound.sampleSlot = 0;
        sound.setParam (ParamId::Gate, 2.0f);
        sound.setParam (ParamId::FilterType, 1.0f);
        sound.setParam (ParamId::FilterFreq, 300.0f);
        sound.setParam (ParamId::FilterReso, 0.6f);
        sound.setParam (ParamId::FilterEnvDepth, 3.0f);
        sound.setParam (ParamId::FilterDecay, 50.0f);
        sound.setParam (ParamId::EqMidGain, 6.0f);

        auto& pattern = project.editPattern (0, 0);
        pattern.step (0, 0).trig = model::TrigType::Sample;
        pattern.step (0, 1).trig = model::TrigType::Lock;
        pattern.step (0, 1).setLock (ParamId::FilterFreq, 8000.0f);
        pattern.step (0, 4).trig = model::TrigType::Sample;
        return project;
    }

    double energy (const render::MultiChannelBuffer& out, int channel, int from, int to)
    {
        double sum = 0.0;
        for (int i = from; i < to; ++i)
            sum += static_cast<double> (out.sample (channel, i)) * out.sample (channel, i);
        return sum;
    }
}

TEST_CASE ("Filter and eq parameters come from the part and the locks", "[core][fx][render]")
{
    model::TrackSound sound;
    sound.setParam (ParamId::FilterType, 3.0f);
    sound.setParam (ParamId::FilterFreq, 500.0f);
    sound.setParam (ParamId::EqHighGain, -6.0f);

    model::Step step;
    step.setLock (ParamId::FilterReso, 0.5f);
    step.setLock (ParamId::FilterDecay, 20.0f);

    const auto p = render::SamplerProcessor::fxParams (sound, step);
    CHECK (p.filter.type == fx::FilterType::HighPass);
    CHECK (p.filter.cutoffHz == 500.0);
    CHECK (p.filter.resonance == 0.5);
    CHECK (p.filter.envDecayMs == 20.0);
    CHECK (p.eq.bands[2].gainDb == -6.0);
    CHECK (p.eq.bands[2].frequency == 8000.0);

    // Valeurs par défaut du modèle = réglages par défaut du traitement (aucun effet).
    CHECK (render::SamplerProcessor::fxParams (model::TrackSound {}, model::Step {}) == fx::TrackFxParams {});

    // Trig Lock : Attack et Decay du filtre n'agissent qu'au départ d'une note.
    model::Step lock;
    lock.setLock (ParamId::FilterAttack, 100.0f);
    CHECK_FALSE (render::SamplerProcessor::lockTrigFxParams (p, lock).has_value());

    lock.setLock (ParamId::FilterType, 1.0f);
    lock.setLock (ParamId::EqLowGain, 3.0f);
    const auto changed = render::SamplerProcessor::lockTrigFxParams (p, lock);
    REQUIRE (changed.has_value());
    CHECK (changed->filter.type == fx::FilterType::LowPass);
    CHECK (changed->filter.cutoffHz == 500.0);
    CHECK (changed->filter.envAttackMs == p.filter.envAttackMs);
    CHECK (changed->eq.bands[0].gainDb == 3.0);
}

TEST_CASE ("Filter and eq pages map their knobs", "[core][fx][knobs]")
{
    CHECK (pageParam (kAmpFilterPage, 0) == ParamId::FilterType);
    CHECK (pageParam (kAmpFilterPage, 5) == ParamId::FilterDecay);
    CHECK (pageParam (kAmpEqPage, 1) == ParamId::EqLowGain);
    CHECK (pageParam (kAmpEqPage, 4) == ParamId::EqHighFreq);
    CHECK (std::strcmp (pageParamName (kAmpFilterPage, 1), "FREQ") == 0);
    CHECK (std::strcmp (pageParamName (kAmpEqPage, 3), "MIDG") == 0);

    CHECK (pageKey (kAmpFilterPage) == kFx1Page); // filtre et EQ dans FX1
    CHECK (pageKey (kAmpEqPage) == kFx1Page);
    CHECK (pageKey (kSrcSetupPage) == kSrcPage);
    CHECK (pageKey (3) == 3);
    CHECK (pageKey (kNumAllPages) == -1);
    CHECK (std::strcmp (pageTitle (kAmpEqPage), "EQ") == 0);
    CHECK (pageTitle (kAmpPage) == nullptr);

    // FUNC + AMP : AMP -> FILTER -> EQ -> AMP ; FUNC + SRC : SRC <-> SETUP ; LFO : rien.
    CHECK (funcPage (kAmpPage, kAmpPage) == kAmpFilterPage);
    CHECK (funcPage (kAmpFilterPage, kAmpPage) == kAmpEqPage);
    CHECK (funcPage (kAmpEqPage, kAmpPage) == kAmpPage);
    CHECK (funcPage (kSrcPage, kAmpPage) == kAmpFilterPage);
    CHECK (funcPage (kSrcPage, kSrcPage) == kSrcSetupPage);
    CHECK (funcPage (kSrcSetupPage, kSrcPage) == kSrcPage);
    CHECK (funcPage (kAmpPage, 3) == kFx1TypePage); // FX1 : page TYPE1 (module 2.6)
    CHECK (funcPage (kAmpPage, -1) == -1);

    CHECK (knobToParam (ParamId::FilterType, 0.5f) == 2.0f);
    CHECK (knobToParam (ParamId::EqMidGain, 0.5f) == 0.0f);
    CHECK (knobToParam (ParamId::FilterEnvDepth, 0.5f) == 0.0f);
    CHECK (knobToParam (ParamId::FilterFreq, 0.5f) == Catch::Approx (632.0f).margin (1.0f)); // milieu géométrique
    CHECK (paramToKnob (ParamId::FilterFreq, 20000.0f) == Catch::Approx (1.0f));

    CHECK (formatParam (ParamId::FilterType, 0.0f) == "OFF");
    CHECK (formatParam (ParamId::FilterType, 4.0f) == "NTCH");
    CHECK (formatParam (ParamId::FilterFreq, 20000.0f) == "20.0k");
    CHECK (formatParam (ParamId::FilterFreq, 1500.0f) == "1.50k");
    CHECK (formatParam (ParamId::EqLowFreq, 120.0f) == "120Hz");
    CHECK (formatParam (ParamId::EqHighGain, -3.0f) == "-3.0dB");
    CHECK (formatParam (ParamId::EqHighGain, 0.0f) == "0dB");
    CHECK (formatParam (ParamId::FilterEnvDepth, 2.5f) == "+2.50");
    CHECK (formatParam (ParamId::FilterDecay, 300.0f) == "300ms");
}

TEST_CASE ("Filter parameters survive save and load", "[core][fx][format]")
{
    auto project = makeFilterProject();
    project.editPattern (0, 0).step (0, 6).setLock (ParamId::EqHighFreq, 12000.0f);

    const auto loaded = model::loadProject (model::saveProject (project));
    REQUIRE (loaded.ok());
    CHECK (loaded.project == project);
}

TEST_CASE ("Older project files load with the filter and eq off", "[core][fx][format]")
{
    // Fichier d'avant le module 2.4 : une part avec Pitch et Rate, sans paramètres 14..25.
    std::vector<std::uint8_t> bytes;
    serial::ByteWriter w (bytes);
    w.u32 (serial::makeTag ('D', 'T', 'P', 'J'));
    w.u32 (1);

    const auto bank = w.beginChunk (serial::makeTag ('B', 'A', 'N', 'K'));
    w.u8 (0);
    const auto part = w.beginChunk (serial::makeTag ('P', 'A', 'R', 'T'));
    w.u8 (0);
    const auto tsnd = w.beginChunk (serial::makeTag ('T', 'S', 'N', 'D'));
    w.u8 (2);

    for (const auto& [id, value] : { std::pair { 0, 3.0f }, std::pair { 13, 0.5f } })
    {
        const auto parm = w.beginChunk (serial::makeTag ('P', 'A', 'R', 'M'));
        w.u16 (static_cast<std::uint16_t> (id));
        w.f32 (value);
        w.endChunk (parm);
    }

    w.endChunk (tsnd);
    w.endChunk (part);
    w.endChunk (bank);

    const auto loaded = model::loadProject (bytes);
    REQUIRE (loaded.ok());

    const auto& sound = loaded.project.part (0, 0).track (2);
    CHECK (sound.param (ParamId::Pitch) == 3.0f);
    CHECK (sound.param (ParamId::Rate) == 0.5f);

    for (int id = model::paramIndex (ParamId::FilterType); id < model::kNumTrackParams; ++id)
        CHECK (sound.params[static_cast<std::size_t> (id)] == model::kParamInfos[id].defaultValue);

    CHECK (render::SamplerProcessor::fxParams (sound, model::Step {}) == fx::TrackFxParams {});
}

TEST_CASE ("Engine filters a track and lock trigs move the cutoff", "[core][fx][render]")
{
    test::VoiceSampleFixture fixture ("fx_render", makeNoise (96000), 48000);
    auto project = makeFilterProject();
    const auto filtered = test::renderSamplerProject (project, fixture, { 512 }, 1.0);

    auto dryProject = project;
    auto& dry = dryProject.editPart (0, dryProject.pattern (0, 0).partIndex).track (0);
    dry.setParam (ParamId::FilterType, 0.0f);
    dry.setParam (ParamId::EqMidGain, 0.0f);
    const auto unfiltered = test::renderSamplerProject (dryProject, fixture, { 512 }, 1.0);

    // Pas 0 : passe-bas à 300 Hz, l'énergie du bruit tombe ; après le trig Lock (pas 1, 8 kHz),
    // elle remonte.
    const int ch = leftOf (0);
    const double closed = energy (filtered, ch, kStep / 2, kStep);
    const double open = energy (filtered, ch, kStep + 500, 2 * kStep);
    CHECK (closed < 0.2 * energy (unfiltered, ch, kStep / 2, kStep));
    CHECK (open > 4.0 * closed);

    // Après le Gate (2 pas + release), la voix se tait mais le filtre résonant rend sa traîne, puis
    // le silence.
    CHECK (filtered.sample (ch, 4 * kStep - 1) == 0.0f);
}

TEST_CASE ("Engine fx render does not depend on block size and does not allocate", "[core][fx][render][realtime]")
{
    test::VoiceSampleFixture fixture ("fx_blocks", makeNoise (96000), 44100, 3000);
    auto project = makeFilterProject();
    project.editPart (0, 0).track (0).machine = model::MachineType::Static;

    const auto regular = test::renderSamplerProject (project, fixture, { 512 }, 1.0);
    const auto irregular = test::renderSamplerProject (project, fixture, { 1, 37, 512, 100, 4096, 3 }, 1.0);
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
    CHECK_FALSE (sampler.trackFx (0).isBypassed());
}

TEST_CASE ("Filtered render matches its stored fingerprint", "[core][fx][reference]")
{
    // Bruit sans fonction de la bibliothèque C, filtre, enveloppe, EQ et trig Lock : même empreinte
    // en Debug et Release.
    test::VoiceSampleFixture fixture ("fx_reference", makeNoise (96000), 48000);
    auto project = makeFilterProject();
    project.editPattern (0, 0).step (0, 4).setLock (ParamId::FilterType, 4.0f);
    project.editPattern (0, 0).step (0, 4).setLock (ParamId::FilterAttack, 20.0f);
    const auto out = test::renderSamplerProject (project, fixture, { 512 }, 0.5);

    constexpr std::uint64_t kFilterFingerprint = 0xb699bb5edab341c4ull; // valeur fixée au module 2.4
    INFO ("empreinte 0x" << std::hex << render::fingerprint (out));
    CHECK (test::referenceFingerprint (out) == kFilterFingerprint);
}

TEST_CASE ("High cut filters above its frequency and reverb send closes the reverb", "[core][fx][render]")
{
    constexpr int kFrames = 4096;
    const auto noise = makeNoise (kFrames);
    const auto energy = [] (const std::vector<float>& v)
    {
        double sum = 0.0;
        for (const float x : v)
            sum += static_cast<double> (x) * x;
        return sum;
    };
    const auto render = [&noise] (const fx::TrackFxParams& params)
    {
        auto chain = std::make_unique<fx::TrackFx>();
        chain->prepare (48000.0);
        chain->set (params, true);
        std::vector<float> left (noise.channel (0), noise.channel (0) + kFrames), right = left;
        chain->process (left.data(), right.data(), kFrames);
        return left;
    };

    const std::vector<float> dry (noise.channel (0), noise.channel (0) + kFrames);
    fx::TrackFxParams params;
    CHECK (render (params) == dry); // valeurs d'origine : bit a bit

    params.highCutHz = 500.0;
    CHECK (energy (render (params)) < 0.2 * energy (dry));

    params = {};
    params.slots[0].type = fx::FxType::Reverb;
    params.slots[0].knobs = { 0.5, 0.0, 0.0, 0.0, 1.0, 1.0 }; // reverb seule
    CHECK (energy (render (params)) > 0.0);
    params.reverbSend = 0.0;
    // Après le fondu d'entrée de l'effet (96 échantillons), plus rien : ni son sec, ni queue.
    const auto wet = render (params);
    CHECK (energy ({ wet.begin() + 200, wet.end() }) < 1.0e-9);
}
