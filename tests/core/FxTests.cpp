#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "AllocationTracker.h"
#include "FxTestSupport.h"

#include <decatrack/core/fx/FxKnobs.h>
#include <decatrack/core/fx/FxMath.h>
#include <decatrack/core/fx/FxSlot.h>

#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

using namespace decatrack;
using fx::FxType;

using namespace decatrack::test::fxslot;

TEST_CASE ("Fx math helpers are accurate", "[core][fxslot]")
{
    for (const double x : { 1.0e-9, 0.001, 0.37, 1.0, 1.5, 2.0, 10.0, 12345.678, 1.0e12 })
        CHECK (fx::log2Deterministic (x) == Catch::Approx (std::log2 (x)).epsilon (1.0e-14).margin (1.0e-14));

    CHECK (fx::log2Deterministic (8.0) == 3.0);

    for (int i = 0; i <= 64; ++i)
    {
        const double p = i / 64.0 - 0.25;
        CHECK (fx::sinCycle (p) == Catch::Approx (std::sin (6.283185307179586 * p)).margin (1.0e-12));
    }

    CHECK (fx::expMap (20.0, 20000.0, 0.0) == 20.0);
    CHECK (fx::expMap (20.0, 20000.0, 1.0) == 20000.0);
    CHECK (fx::expMap (20.0, 20000.0, 0.5) == Catch::Approx (std::sqrt (20.0 * 20000.0)).epsilon (1.0e-12));
    CHECK (fx::softClip (10.0) == 1.0);
    CHECK (fx::softClip (-3.0) == -1.0);
    CHECK (fx::softClip (0.001) == Catch::Approx (0.001).epsilon (1.0e-5));
    CHECK (fx::wetDry (1.0, 2.0, 0.5) == 3.0);
    CHECK (fx::wetDry (1.0, 2.0, 0.0) == 1.0);
    CHECK (fx::wetDry (1.0, 2.0, 1.0) == 2.0);
}

TEST_CASE ("Fx knob tables give names defaults and ranges", "[core][fxslot]")
{
    CHECK (fx::fxTypeFromValue (2.0) == FxType::Reverb);
    CHECK (fx::fxTypeFromValue (99.0) == FxType::Off);
    CHECK (std::string (fx::fxTypeName (FxType::Spatial)) == "SPAT");
    CHECK (std::string (fx::fxKnobInfo (FxType::Delay, 0).name) == "TIME");
    CHECK (fx::fxKnobInfo (FxType::Lofi, 4).name == nullptr);
    CHECK (fx::fxKnobInfo (FxType::Off, 0).name == nullptr);
    CHECK (fx::fxDefaultKnobs (FxType::Delay)[3] == 1.0); // SYNC

    namespace k = fx::knobs;
    CHECK (k::delayDivision (0.5) == 7);
    CHECK (k::delayDivisionQuarters (7) == 0.75);
    CHECK (std::string (k::delayDivisionName (7)) == "1/8D");
    CHECK (k::delayDivision (1.0) == k::kNumDelayDivisions - 1);
    CHECK (k::delayDivisionQuarters (k::kNumDelayDivisions - 1) == 4.0);
    CHECK (k::lofiBits (0.0) == 24);
    CHECK (k::lofiBits (1.0) == 2);
    CHECK (k::lofiRateRatio (0.0) == 1.0);
    CHECK (k::compRatio (0.0) == 1.0);
    CHECK (k::spatialHaasMs (0.5) == 0.0);
    CHECK (k::spatialMonoHz (0.0) == 0.0);
}

TEST_CASE ("Fx slot off passes the signal bit for bit", "[core][fxslot]")
{
    fx::FxSlot slot;
    slot.prepare (kRate);
    CHECK (slot.isBypassed());

    const auto input = noiseBurst (4000, 4000);
    const auto output = runSlot (slot, input, { 512 });
    CHECK (output.left == input.left);
    CHECK (output.right == input.right);

    // Après un passage par un effet puis retour à Off (fondu fini) : de nouveau bit à bit.
    slot.set (settingsFor (FxType::Chorus));
    runSlot (slot, input, { 512 });
    slot.set ({});
    runSlot (slot, input, { 512 });
    CHECK (slot.isBypassed());
    const auto again = runSlot (slot, input, { 64 });
    CHECK (again.left == input.left);
}

TEST_CASE ("Each fx type processes without denormals and goes to sleep after its tail", "[core][fxslot]")
{
    for (const auto type : kAllTypes)
    {
        INFO ("type " << fx::fxTypeName (type));
        auto slot = makeSlot (type);
        const auto output = runSlot (*slot, noiseBurst (2400, static_cast<int> (10.0 * kRate)), { 480 });

        bool finite = true, subnormal = false;
        double peak = 0.0;

        for (std::size_t i = 0; i < output.left.size(); ++i)
        {
            for (const float v : { output.left[i], output.right[i] })
            {
                finite = finite && std::isfinite (v);
                subnormal = subnormal || std::fpclassify (v) == FP_SUBNORMAL;
                peak = std::max (peak, static_cast<double> (std::abs (v)));
            }
        }

        CHECK (finite);
        CHECK_FALSE (subnormal);
        CHECK (peak > 0.01);
        CHECK (peak < 4.0);
        CHECK (slot->isSleeping());
        CHECK (output.left.back() == 0.0f);
    }
}

TEST_CASE ("Delay echoes follow the tempo and continue after the input", "[core][fxslot]")
{
    for (const double samplesPerQuarter : { 24000.0, 12000.0 })
    {
        fx::FxSlot slot;
        slot.prepare (kRate);
        slot.setTempo (samplesPerQuarter);
        auto settings = settingsFor (FxType::Delay);
        settings.knobs[0] = 8.5 / 14.0; // division 8 : une noire
        settings.knobs[2] = 1.0;        // TONE ouvert
        settings.knobs[5] = 1.0;        // traité seul
        slot.set (settings);

        Stereo impulse { std::vector<float> (60000), std::vector<float> (60000) };
        impulse.left[0] = impulse.right[0] = 1.0f;
        const auto out = runSlot (slot, impulse, { 333 });

        std::size_t loudest = 1;
        for (std::size_t i = 1; i < out.left.size() / 2 + 6000; ++i)
            if (std::abs (out.left[i]) > std::abs (out.left[loudest]))
                loudest = i;

        INFO ("noire " << samplesPerQuarter << " echo " << loudest);
        CHECK (std::abs (static_cast<double> (loudest) - samplesPerQuarter) <= 2.0);
        CHECK (out.left[200] == 0.0f); // MIX 1 : pas de signal sec (après le fondu depuis Off)
        CHECK (slot.getDelay().targetDelay() == samplesPerQuarter);
    }
}

TEST_CASE ("Fx slot render does not depend on block size", "[core][fxslot][realtime]")
{
    for (const auto type : kAllTypes)
    {
        INFO ("type " << fx::fxTypeName (type));
        auto changed = settingsFor (type);
        changed.knobs[0] = 0.8;
        changed.knobs[5] = 0.7;
        fx::FxKnobValues lfo { 0.1, -0.2, 0.05, 0.0, 0.3, -0.1 };

        const std::vector<Change> changes {
            { 0, settingsFor (type) },
            { 7000, changed, lfo, true },
            { 13001, settingsFor (type == FxType::Reverb ? FxType::Delay : FxType::Reverb) },
            { 20000, changed },
        };

        const auto input = noiseBurst (16000, 30000);
        fx::FxSlot a, b;
        a.prepare (kRate);
        b.prepare (kRate);
        const auto regular = runSlot (a, input, { 512 }, changes);
        const auto irregular = runSlot (b, input, { 1, 37, 512, 100, 4096, 3 }, changes);
        CHECK (regular.left == irregular.left);
        CHECK (regular.right == irregular.right);
    }
}

TEST_CASE ("Fx slot does not allocate while processing", "[core][fxslot][realtime]")
{
    fx::FxSlot slot;
    slot.prepare (kRate);
    auto input = noiseBurst (8000, 8000);
    std::size_t allocations = 0;

    for (const auto type : kAllTypes)
    {
        test::ScopedAllocationCounter counter;
        slot.set (settingsFor (type));
        slot.setTempo (20000.0);
        slot.setModulation ({ 0.1, 0.1, 0.1, 0.1, 0.1, 0.1 }, 32);
        slot.process (input.left.data(), input.right.data(), static_cast<int> (input.left.size()));
        allocations += counter.allocations();
    }

    CHECK (allocations == 0);
}

TEST_CASE ("Changing fx type fades without a click", "[core][fxslot]")
{
    // Sinus de 100 Hz : pas de plus de 0.0066 d'un échantillon à l'autre. Passer du delay (échos
    // forts) au chorus puis à Off sans fondu sauterait bien plus.
    const int total = 48000;
    Stereo sine { std::vector<float> (total), std::vector<float> (total) };

    for (int i = 0; i < total; ++i)
        sine.left[static_cast<std::size_t> (i)] = sine.right[static_cast<std::size_t> (i)]
            = static_cast<float> (0.5 * fx::sinCycle (100.0 * i / kRate));

    auto delay = settingsFor (FxType::Delay);
    delay.knobs[1] = 0.9;
    delay.knobs[5] = 1.0;

    fx::FxSlot slot;
    slot.prepare (kRate);
    const auto out = runSlot (slot, sine, { 256 }, { { 0, delay }, { 30001, settingsFor (FxType::Chorus) }, { 40001, {} } });

    double before = 0.0, around = 0.0;
    for (int i = 20001; i < 30000; ++i)
        before = std::max (before, static_cast<double> (std::abs (out.left[static_cast<std::size_t> (i)] - out.left[static_cast<std::size_t> (i - 1)])));
    for (int i = 29990; i < 40200; ++i)
        around = std::max (around, static_cast<double> (std::abs (out.left[static_cast<std::size_t> (i)] - out.left[static_cast<std::size_t> (i - 1)])));

    CHECK (around < before + 0.05);
    CHECK (slot.isBypassed());
    CHECK (out.left[total - 1] == sine.left[total - 1]);
}

TEST_CASE ("Compressor lofi and spatializer shape the signal", "[core][fxslot]")
{
    Stereo sine { std::vector<float> (24000), std::vector<float> (24000) };
    for (std::size_t i = 0; i < sine.left.size(); ++i)
        sine.left[i] = sine.right[i] = static_cast<float> (0.9 * fx::sinCycle (220.0 * static_cast<double> (i) / kRate));

    auto comp = makeSlot (FxType::Comp); // seuil -18 dB, 4.5:1
    runSlot (*comp, sine, { 512 });
    CHECK (comp->getComp().gainReduction() < 0.5);

    auto lofi = settingsFor (FxType::Lofi);
    lofi.knobs = { 1.0, 0.0, 0.0, 1.0, 0.5, 1.0 }; // 2 bits, sans blocage ni saturation
    fx::FxSlot crusher;
    crusher.prepare (kRate);
    crusher.set (lofi);
    const auto crushed = runSlot (crusher, sine, { 512 });
    CHECK (crushed.left != sine.left);

    // Spatializer : largeur 0 -> mono exact ; Haas à droite -> le canal droit est en retard.
    auto spatial = settingsFor (FxType::Spatial);
    spatial.knobs = { 0.0, 0.5, 0.0, 0.5, 0.5, 0.5 };
    fx::FxSlot narrow;
    narrow.prepare (kRate);
    narrow.set (spatial);
    auto wide = noiseBurst (24000, 24000);
    const auto mono = runSlot (narrow, wide, { 512 });
    for (std::size_t i = 200; i < mono.left.size(); i += 97) // après le fondu depuis Off
        CHECK (mono.left[i] == mono.right[i]);

    spatial.knobs = { 0.5, 0.5 + 10.0 / 60.0, 0.0, 0.5, 0.5, 0.5 }; // +10 ms
    fx::FxSlot haas;
    haas.prepare (kRate);
    haas.set (spatial);
    const auto delayed = runSlot (haas, sine, { 512 });
    CHECK (delayed.right[1000 + 480] == Catch::Approx (delayed.left[1000]).margin (1.0e-4));
}

TEST_CASE ("Delay send feeds the line without touching the dry sound", "[core][fxslot]")
{
    auto settings = settingsFor (FxType::Delay);
    settings.knobs[1] = 0.0; // un seul echo

    const auto render = [&] (double send)
    {
        auto slot = std::make_unique<fx::FxSlot>();
        slot->prepare (kRate);
        slot->set (settings, send);
        return runSlot (*slot, noiseBurst (480, 48000), { 512 });
    };

    const auto full = render (1.0), half = render (0.5), none = render (0.0);
    const auto dry = noiseBurst (480, 48000);

    // Sans envoi : le son sec seul, aucun echo ; avec la moitie, des echos moitie moins forts.
    CHECK (none.left == dry.left);
    float echoFull = 0.0f, echoHalf = 0.0f;

    for (std::size_t i = 4800; i < full.left.size(); ++i)
    {
        echoFull = std::max (echoFull, std::abs (full.left[i]));
        echoHalf = std::max (echoHalf, std::abs (half.left[i]));
    }

    CHECK (echoFull > 0.01f);
    CHECK (echoHalf == Catch::Approx (0.5f * echoFull).epsilon (0.01));
    CHECK (std::equal (full.left.begin(), full.left.begin() + 480, half.left.begin()));
}
