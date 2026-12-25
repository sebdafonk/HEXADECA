#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "FxTestSupport.h"
#include "SamplerTestSupport.h"
#include "VoiceTestSupport.h"
#include "ReferenceFingerprint.h"

#include <decatrack/core/fx/FxMath.h>
#include <decatrack/core/render/RenderCompare.h>
#include <decatrack/core/session/ControlMapping.h>
#include <decatrack/core/session/FxMapping.h>

#include <cmath>

// Module 2c : EQ DJ et comb filter.
using namespace decatrack;
using namespace decatrack::session;
using namespace decatrack::test::fxslot;
using Catch::Approx;
using model::ParamId;

namespace
{
    constexpr int kTotal = 24000;

    Stereo sine (double hz)
    {
        Stereo s { std::vector<float> (kTotal), std::vector<float> (kTotal) };

        for (int i = 0; i < kTotal; ++i)
            s.left[static_cast<std::size_t> (i)] = s.right[static_cast<std::size_t> (i)]
                = static_cast<float> (0.25 * fx::sinCycle (hz * i / kRate));

        return s;
    }

    // Gain en dB du slot sur une sinusoïde, régime établi (seconde moitié).
    double gainDb (const fx::FxSlotSettings& settings, double hz)
    {
        fx::FxSlot slot;
        slot.prepare (kRate);
        slot.set (settings);
        const auto in = sine (hz);
        const auto out = runSlot (slot, in, { 512 });
        double before = 0.0, after = 0.0;

        for (int i = kTotal / 2; i < kTotal; ++i)
        {
            const auto k = static_cast<std::size_t> (i);
            before += static_cast<double> (in.left[k]) * in.left[k];
            after += static_cast<double> (out.left[k]) * out.left[k];
        }

        return 10.0 * std::log10 (after / before + 1.0e-20);
    }

    fx::FxSlotSettings djEq (double low, double mid, double high)
    {
        auto settings = settingsFor (FxType::DjEq); // croisements à 200 Hz et 4 kHz
        settings.knobs[3] = low;
        settings.knobs[4] = mid;
        settings.knobs[5] = high;
        return settings;
    }

    // Comb accordé sur la note MIDI donnée.
    fx::FxSlotSettings comb (int note)
    {
        auto settings = settingsFor (FxType::Comb);
        settings.knobs[0] = (note - 24) / 96.0;
        return settings;
    }

    template <typename Enum>
    float asValue (Enum e) { return static_cast<float> (static_cast<int> (e)); }
}

TEST_CASE ("DJ EQ is flat at 0 dB", "[core][fxslot][djeq]")
{
    for (const double hz : { 40.0, 200.0, 900.0, 4000.0, 12000.0 })
    {
        INFO (hz << " Hz");
        CHECK (gainDb (djEq (0.5, 0.5, 0.5), hz) == Approx (0.0).margin (0.1));
    }
}

TEST_CASE ("DJ EQ kills and boosts each band", "[core][fxslot][djeq]")
{
    CHECK (gainDb (djEq (0.0, 0.5, 0.5), 40.0) < -40.0);
    CHECK (gainDb (djEq (0.0, 0.5, 0.5), 8000.0) == Approx (0.0).margin (0.2));
    CHECK (gainDb (djEq (0.5, 0.0, 0.5), 900.0) < -40.0);
    CHECK (gainDb (djEq (0.5, 0.0, 0.5), 40.0) == Approx (0.0).margin (0.2));
    CHECK (gainDb (djEq (0.5, 0.5, 0.0), 14000.0) < -40.0);
    CHECK (gainDb (djEq (0.5, 0.5, 0.0), 200.0) == Approx (0.0).margin (0.2));
    CHECK (gainDb (djEq (0.0, 0.0, 0.0), 900.0) < -90.0);
    CHECK (gainDb (djEq (1.0, 0.5, 0.5), 40.0) == Approx (12.0).margin (0.2));
    CHECK (gainDb (djEq (0.5, 0.5, 1.0), 14000.0) == Approx (12.0).margin (0.3));
    CHECK (fx::knobs::djGain (0.5) == 1.0);
}

TEST_CASE ("Comb resonates on its note", "[core][fxslot][comb]")
{
    // La 4 (440 Hz) : résonance à 440 et 880, creux entre les deux.
    CHECK (gainDb (comb (69), 440.0) > 6.0);
    CHECK (gainDb (comb (69), 880.0) > 4.0);
    CHECK (gainDb (comb (69), 660.0) < -6.0);

    // Passe-bas fermé dans la boucle : la note reste juste.
    auto dark = comb (57); // 220 Hz
    dark.knobs[2] = 0.25;
    CHECK (gainDb (dark, 220.0) > gainDb (dark, 220.0 * 1.03) + 1.0);
    CHECK (gainDb (dark, 220.0) > gainDb (dark, 220.0 / 1.03) + 1.0);

    // TUNE à fond : deux demi-tons plus haut.
    auto tuned = comb (69);
    tuned.knobs[1] = 1.0;
    CHECK (gainDb (tuned, 493.88) > 6.0);
}

TEST_CASE ("Comb keeps ringing after the input", "[core][fxslot][comb]")
{
    fx::FxSlot slot;
    slot.prepare (kRate);
    slot.set (comb (33)); // 55 Hz : retard long
    const auto out = runSlot (slot, noiseBurst (480, 48000), { 512 });
    float tail = 0.0f;

    for (std::size_t i = 4800; i < 9600; ++i)
        tail = std::max (tail, std::abs (out.left[i]));

    CHECK (tail > 0.01f);
}

TEST_CASE ("DJ EQ and comb are choices of both FX lists", "[core][session][fx]")
{
    for (const auto type : { FxType::DjEq, FxType::Comb })
    {
        model::TrackSound sound;
        chooseFx1 (sound, static_cast<int> (type));
        CHECK (fx1Choice (sound) == static_cast<int> (type));
        CHECK (partFxSlot (sound, 0).type == type);
        setFxType (sound, 1, asValue (type));
        CHECK (partFxSlot (sound, 1).type == type);
    }

    // 9 et 10 restent FILTER et EQ : aucun effet de slot.
    CHECK (fx::fxTypeFromValue (9.0) == FxType::Off);
    CHECK (fx::fxTypeFromValue (10.0) == FxType::Off);

    CHECK (formatParam (ParamId::Fx2Type, asValue (FxType::DjEq)) == "DJEQ");
    CHECK (formatParam (ParamId::Fx1Type, asValue (FxType::Comb)) == "COMB");
    CHECK (formatFxKnob (djEq (0.0, 0.5, 1.0), 3) == "KILL");
    CHECK (formatFxKnob (djEq (0.0, 0.5, 1.0), 4) == "0dB");
    CHECK (formatFxKnob (djEq (0.0, 0.5, 1.0), 5) == "+12.0dB");
    CHECK (formatFxKnob (comb (69), 0) == "A4");
    CHECK_FALSE (fxKnobUsed (FxType::DjEq, 1));
    CHECK_FALSE (fxKnobUsed (FxType::Comb, 4));
}

TEST_CASE ("DJ EQ and comb render matches its stored fingerprint", "[core][fx2][reference]")
{
    // Deux pistes : DJ EQ puis comb, avec un LFO sur un réglage du comb et un p-lock de gain.
    render::MultiChannelBuffer noise (1, 12000);
    std::uint32_t seed = 11u;

    for (std::int64_t k = 0; k < 12000; ++k)
    {
        seed = seed * 1664525u + 1013904223u;
        noise.channel (0)[k] = static_cast<float> (static_cast<double> (seed >> 8) / 16777216.0 - 0.5);
    }

    test::VoiceSampleFixture fixture ("tone_fx_reference", noise, 48000);
    model::Project project;
    constexpr FxType kTypes[2][2] = { { FxType::DjEq, FxType::Comb }, { FxType::Comb, FxType::DjEq } };

    for (int t = 0; t < 2; ++t)
    {
        auto& sound = project.editPart (0, project.pattern (0, 0).partIndex).track (t);
        sound.machine = model::MachineType::Flex;
        sound.sampleSlot = 0;
        project.editPattern (0, 0).step (t, t).trig = model::TrigType::Sample;
        setFxType (sound, 0, asValue (kTypes[t][0]));
        setFxType (sound, 1, asValue (kTypes[t][1]));
    }

    auto& second = project.editPart (0, project.pattern (0, 0).partIndex).track (1);
    second.setParam (model::lfoParam (0, model::LfoField::Dest), asValue (mod::LfoDest::Fx1A));
    second.setParam (model::lfoParam (0, model::LfoField::Depth), 0.3f);
    project.editPattern (0, 0).step (0, 0).setLock (ParamId::Fx1D, 0.0f); // grave coupé sur ce pas

    const auto out = test::renderSamplerProject (project, fixture, { 512 }, 0.75);
    const auto blocks = test::renderSamplerProject (project, fixture, { 1, 37, 4096 }, 0.75);
    CHECK (render::fingerprint (out) == render::fingerprint (blocks));

    constexpr std::uint64_t kToneFxFingerprint = 0x1ffd8ed05ea1805bull; // valeur fixée au module 2c
    INFO ("empreinte 0x" << std::hex << render::fingerprint (out));
    CHECK (test::referenceFingerprint (out) == kToneFxFingerprint);
}
