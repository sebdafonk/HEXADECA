#include <catch2/catch_test_macros.hpp>

#include "AllocationTracker.h"
#include "SamplerTestSupport.h"
#include "VoiceTestSupport.h"
#include "ReferenceFingerprint.h"

#include <decatrack/core/fx/FxKnobs.h>
#include <decatrack/core/model/ProjectSerializer.h>
#include <decatrack/core/render/RenderCompare.h>
#include <decatrack/core/serial/ByteStream.h>
#include <decatrack/core/session/ControlMapping.h>
#include <decatrack/core/session/FxMapping.h>

#include <cstring>
#include <memory>

using namespace decatrack;
using fx::FxType;
using model::ParamId;
using namespace decatrack::session;

namespace
{
    constexpr int kQuarter = 24000; // 48 kHz, 120 BPM

    template <typename Enum>
    float asValue (Enum e) { return static_cast<float> (static_cast<int> (e)); }

    int leftOf (int track) { return trackOutputBus (track) * kChannelsPerBus; }

    model::TrackSound& soundOf (model::Project& project, int track)
    {
        return project.editPart (0, project.pattern (0, 0).partIndex).track (track);
    }

    render::MultiChannelBuffer makeNoise (std::int64_t frames)
    {
        render::MultiChannelBuffer buffer (1, frames);
        std::uint32_t seed = 11u;

        for (std::int64_t k = 0; k < frames; ++k)
        {
            seed = seed * 1664525u + 1013904223u;
            buffer.channel (0)[k] = static_cast<float> (static_cast<double> (seed >> 8) / 16777216.0 - 0.5);
        }

        return buffer;
    }

    // T1 et T2 sur le slot Flex 0, un trig Sample au pas 0 ; T1 : delay d'une noire dans FX1 ;
    // T2 : reverb dans FX2.
    model::Project makeFxProject()
    {
        model::Project project;

        for (int t = 0; t < 2; ++t)
        {
            auto& sound = soundOf (project, t);
            sound.machine = model::MachineType::Flex;
            sound.sampleSlot = 0;
            project.editPattern (0, 0).step (t, 0).trig = model::TrigType::Sample;
        }

        auto& t1 = soundOf (project, 0);
        setFxType (t1, 0, asValue (FxType::Delay));
        t1.setParam (ParamId::Fx1A, 8.5f / 14.0f); // une noire
        t1.setParam (ParamId::Fx1B, 0.5f);
        t1.setParam (ParamId::Fx1F, 0.5f);
        setFxType (soundOf (project, 1), 1, asValue (FxType::Reverb));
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

TEST_CASE ("Fx parameters come from the part and the locks", "[core][fx2][render]")
{
    auto project = makeFxProject();
    const auto& sound = project.part (0, 0).track (0);

    model::Step step;
    step.trig = model::TrigType::Sample;
    step.setLock (ParamId::Fx2Type, 3.0f);
    step.setLock (ParamId::Fx1C, 0.25f);

    const auto p = render::SamplerProcessor::fxParams (sound, step);
    CHECK (p.slots[0].type == FxType::Delay);
    CHECK (p.slots[0].knobs[0] == static_cast<double> (8.5f / 14.0f));
    CHECK (p.slots[0].knobs[2] == 0.25);
    CHECK (p.slots[1].type == FxType::Chorus);
    CHECK (p.slots[1].knobs[0] == 0.5); // part : réglage par défaut du modèle

    // Trig Lock : seuls les réglages verrouillés changent.
    model::Step lockOnly;
    lockOnly.trig = model::TrigType::Lock;
    lockOnly.setLock (ParamId::Fx1Type, 2.0f);
    const auto locked = render::SamplerProcessor::lockTrigFxParams (p, lockOnly);
    REQUIRE (locked.has_value());
    CHECK (locked->slots[0].type == FxType::Reverb);
    CHECK (locked->slots[0].knobs == p.slots[0].knobs);
    CHECK (locked->slots[1] == p.slots[1]);
    CHECK (locked->filter == p.filter);
}

TEST_CASE ("Fx pages map their knobs and types", "[core][fx2][knobs]")
{
    for (int knob = 0; knob < kParamsPerPage; ++knob)
    {
        CHECK (pageParam (kFx1Page, knob) == model::fxKnobParam (0, knob));
        CHECK (pageParam (kFx1Page + 1, knob) == model::fxKnobParam (1, knob));
    }

    CHECK (pageParam (kFx1TypePage, 0) == ParamId::Fx1Type);
    CHECK (pageParam (kFx1TypePage + 1, 0) == ParamId::Fx2Type);
    CHECK_FALSE (pageParam (kFx1TypePage, 1).has_value());
    CHECK (pageKey (kFx1TypePage + 1) == kFx1Page + 1);
    CHECK (std::strcmp (pageTitle (kFx1TypePage), "TYPE1") == 0);
    CHECK (funcPage (kSrcPage, kFx1Page) == kFx1TypePage);
    CHECK (funcPage (kFx1TypePage, kFx1Page) == kFx1Page);
    CHECK (funcPage (kFx1Page + 1, kFx1Page + 1) == kFx1TypePage + 1);

    CHECK (knobToParam (ParamId::Fx1Type, 0.5f) == 3.0f); // ordre de la liste : CHO au milieu
    CHECK (knobToParam (ParamId::Fx2Type, 0.5f) == 8.0f); // SPAT
    CHECK (knobToParam (ParamId::Fx2D, 0.12345f) == 0.123f);
    CHECK (formatParam (ParamId::Fx1Type, 2.0f) == "REV");
    CHECK (formatParam (ParamId::Lfo1Dest, 13.0f) == "F1A");
    CHECK (formatParam (ParamId::Lfo2Dest, 24.0f) == "F2F");

    // Changer de type remet les réglages par défaut de ce type ; noms et valeurs selon le type.
    model::TrackSound sound;
    setFxType (sound, 1, 1.0f);
    const auto slot = partFxSlot (sound, 1);
    CHECK (slot.type == FxType::Delay);
    for (int knob = 0; knob < fx::kFxKnobs; ++knob)
        CHECK (slot.knobs[static_cast<std::size_t> (knob)] == static_cast<float> (fx::fxDefaultKnobs (FxType::Delay)[static_cast<std::size_t> (knob)]));
    CHECK (std::strcmp (fxKnobName (FxType::Delay, 0), "TIME") == 0);
    CHECK (std::strcmp (fxKnobName (FxType::Spatial, 5), "-") == 0);
    CHECK (formatFxKnob (slot, 0) == "1/8D");
    CHECK (formatFxKnob (slot, 3) == "ON");
    CHECK (fxParamDefault (sound, ParamId::Fx2E) == 0.0f); // PING du delay
    CHECK (fxParamDefault (sound, ParamId::Fx1E) == 0.5f); // slot 1 Off

    auto free = slot;
    free.knobs[3] = 0.0;
    free.knobs[0] = 1.0;
    CHECK (formatFxKnob (free, 0) == "2.00s");
    CHECK (formatFxKnob ({ FxType::Comp, fx::fxDefaultKnobs (FxType::Comp) }, 0) == "-18.0dB");
    CHECK (formatFxKnob ({ FxType::Lofi, fx::fxDefaultKnobs (FxType::Lofi) }, 4) == "-");
}

TEST_CASE ("Fx parameters survive save and load", "[core][fx2][format]")
{
    auto project = makeFxProject();
    project.editPattern (0, 0).step (0, 3).trig = model::TrigType::Lock;
    project.editPattern (0, 0).step (0, 3).setLock (ParamId::Fx1Type, 7.0f);

    const auto loaded = model::loadProject (model::saveProject (project));
    REQUIRE (loaded.ok());
    CHECK (loaded.project == project);
}

TEST_CASE ("Older project files load with the fx slots off", "[core][fx2][format]")
{
    // Fichier d'avant le module 2.6 : une part avec un LFO réglé, sans paramètres 63..76.
    std::vector<std::uint8_t> bytes;
    serial::ByteWriter w (bytes);
    w.u32 (serial::makeTag ('D', 'T', 'P', 'J'));
    w.u32 (1);
    const auto bank = w.beginChunk (serial::makeTag ('B', 'A', 'N', 'K'));
    w.u8 (0);
    const auto part = w.beginChunk (serial::makeTag ('P', 'A', 'R', 'T'));
    w.u8 (0);
    const auto tsnd = w.beginChunk (serial::makeTag ('T', 'S', 'N', 'D'));
    w.u8 (1);
    const auto parm = w.beginChunk (serial::makeTag ('P', 'A', 'R', 'M'));
    w.u16 (static_cast<std::uint16_t> (ParamId::Lfo1Dest));
    w.f32 (2.0f);
    w.endChunk (parm);
    w.endChunk (tsnd);
    w.endChunk (part);
    w.endChunk (bank);

    const auto loaded = model::loadProject (bytes);
    REQUIRE (loaded.ok());
    const auto& sound = loaded.project.part (0, 0).track (1);
    CHECK (sound.param (ParamId::Lfo1Dest) == 2.0f);

    for (int id = model::paramIndex (ParamId::Fx1Type); id < model::kNumTrackParams; ++id)
        CHECK (sound.params[static_cast<std::size_t> (id)] == model::kParamInfos[id].defaultValue);

    const auto p = render::SamplerProcessor::fxParams (sound, model::Step {});
    CHECK (p.slots[0].type == FxType::Off);
    CHECK (p.slots[1].type == FxType::Off);
}

TEST_CASE ("Engine delay and reverb tails continue after the note", "[core][fx2][render]")
{
    test::VoiceSampleFixture fixture ("fx2_tails", makeNoise (2400), 48000);
    const auto project = makeFxProject();
    const auto wet = test::renderSamplerProject (project, fixture, { 512 }, 1.0);

    auto dryProject = project;
    setFxType (soundOf (dryProject, 0), 0, 0.0f);
    setFxType (soundOf (dryProject, 1), 1, 0.0f);
    const auto dry = test::renderSamplerProject (dryProject, fixture, { 512 }, 1.0);

    // T1 : le sample (50 ms) est fini bien avant la noire ; l'écho revient une noire après.
    const int t1 = leftOf (0);
    CHECK (energy (dry, t1, kQuarter, kQuarter + 2400) == 0.0);
    CHECK (energy (wet, t1, kQuarter, kQuarter + 2400) > 0.05 * energy (dry, t1, 0, 2400));
    CHECK (energy (wet, t1, 4000, kQuarter - 100) < 1.0e-12); // rien entre la note et l'écho

    // T2 : la reverb continue après la note.
    const int t2 = leftOf (1);
    CHECK (energy (dry, t2, 6000, 12000) == 0.0);
    CHECK (energy (wet, t2, 6000, 12000) > 1.0e-3);

    // Pistes sans effet : inchangées.
    CHECK (energy (wet, leftOf (2), 0, 48000) == 0.0);
}

TEST_CASE ("Engine fx render does not depend on block size and does not allocate", "[core][fx2][render][realtime]")
{
    test::VoiceSampleFixture fixture ("fx2_blocks", makeNoise (24000), 44100);
    auto project = makeFxProject();
    auto& t1 = soundOf (project, 0);
    setFxType (t1, 1, asValue (FxType::Chorus));
    t1.setParam (model::lfoParam (0, model::LfoField::Dest), asValue (mod::LfoDest::Fx2F));
    t1.setParam (model::lfoParam (0, model::LfoField::Depth), 0.8f);
    t1.setParam (model::lfoParam (0, model::LfoField::Speed), 64.0f);

    auto& pattern = project.editPattern (0, 0);
    pattern.step (0, 2).trig = model::TrigType::Lock;
    pattern.step (0, 2).setLock (ParamId::Fx1Type, asValue (FxType::Phaser));
    pattern.step (0, 2).setLock (ParamId::Fx2B, 0.9f);
    pattern.step (0, 5).trig = model::TrigType::Sample;
    pattern.step (1, 6).trig = model::TrigType::Sample;
    pattern.step (1, 6).setLock (ParamId::Fx2Type, asValue (FxType::Comp));

    const auto regular = test::renderSamplerProject (project, fixture, { 512 }, 1.0);
    const auto irregular = test::renderSamplerProject (project, fixture, { 1, 37, 512, 100, 4096, 3 }, 1.0);
    CHECK (render::compareRenders (regular, irregular).identical);

    // La modulation par le LFO change bien le rendu.
    auto still = project;
    soundOf (still, 0).setParam (model::lfoParam (0, model::LfoField::Depth), 0.0f);
    CHECK_FALSE (render::compareRenders (regular, test::renderSamplerProject (still, fixture, { 512 }, 1.0)).identical);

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
    CHECK (sampler.trackFx (2).isBypassed());
}

TEST_CASE ("Fx render matches its stored fingerprint", "[core][fx2][reference]")
{
    // Les huit effets sur quatre pistes, delay synchronisé, LFO sur un réglage : même empreinte en
    // Debug et Release.
    test::VoiceSampleFixture fixture ("fx2_reference", makeNoise (12000), 48000);
    auto project = makeFxProject();
    constexpr FxType kTypes[4][2] = { { FxType::Delay, FxType::Flanger }, { FxType::Chorus, FxType::Reverb },
                                      { FxType::Phaser, FxType::Comp }, { FxType::Lofi, FxType::Spatial } };

    for (int t = 0; t < 4; ++t)
    {
        auto& sound = soundOf (project, t);
        sound.machine = model::MachineType::Flex;
        sound.sampleSlot = 0;
        project.editPattern (0, 0).step (t, t).trig = model::TrigType::Sample;

        for (int s = 0; s < 2; ++s)
            setFxType (sound, s, asValue (kTypes[t][s]));
    }

    soundOf (project, 2).setParam (model::lfoParam (1, model::LfoField::Dest), asValue (mod::LfoDest::Fx1C));
    soundOf (project, 2).setParam (model::lfoParam (1, model::LfoField::Depth), -0.6f);
    const auto out = test::renderSamplerProject (project, fixture, { 512 }, 0.75);

    constexpr std::uint64_t kFxFingerprint = 0xf5369f8e265e7384ull; // valeur fixée au module 2.6
    INFO ("empreinte 0x" << std::hex << render::fingerprint (out));
    CHECK (test::referenceFingerprint (out) == kFxFingerprint);
}

TEST_CASE ("Delay send render matches its stored fingerprint", "[core][fx2][reference]")
{
    // Delay sans envoi dans la part, envoye par les p-locks de deux pas (un de 75 %, un entier).
    test::VoiceSampleFixture fixture ("fx2_send", makeNoise (6000), 48000);
    auto project = makeFxProject();
    auto& sound = soundOf (project, 0);
    sound.machine = model::MachineType::Flex;
    sound.sampleSlot = 0;
    setFxType (sound, 1, asValue (FxType::Delay));
    sound.setParam (ParamId::DelaySend, 0.0f);

    auto& pattern = project.editPattern (0, 0);

    for (int s = 0; s < 6; ++s)
        pattern.step (0, s).trig = model::TrigType::Sample;

    pattern.step (0, 1).setLock (ParamId::DelaySend, 0.75f);
    pattern.step (0, 4).setLock (ParamId::DelaySend, 1.0f);

    const auto out = test::renderSamplerProject (project, fixture, { 512 }, 1.0);
    CHECK (render::compareRenders (out, test::renderSamplerProject (project, fixture, { 1, 37, 4096, 3 }, 1.0)).identical);

    auto unsent = project;
    unsent.editPattern (0, 0).step (0, 1).setLock (ParamId::DelaySend, 0.0f);
    CHECK_FALSE (render::compareRenders (out, test::renderSamplerProject (unsent, fixture, { 512 }, 1.0)).identical);

    constexpr std::uint64_t kSendFingerprint = 0x6bb66943c0cf1a0dull; // valeur fixée avec le SEND du delay
    INFO ("empreinte 0x" << std::hex << render::fingerprint (out));
    CHECK (test::referenceFingerprint (out) == kSendFingerprint);
}
