#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "AllocationTracker.h"

#include <decatrack/core/fx/TrackFx.h>

#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

using namespace decatrack;

namespace
{
    constexpr double kRate = 48000.0;
    constexpr double kPi = 3.14159265358979323846;

    // Gain crête d'un sinus d'amplitude 0.5 à travers fx, une fois le régime établi.
    double sineGain (fx::TrackFx& effect, double frequency)
    {
        const int total = 48000;
        std::vector<float> left (static_cast<std::size_t> (total)), right (static_cast<std::size_t> (total));

        for (int i = 0; i < total; ++i)
            left[static_cast<std::size_t> (i)] = right[static_cast<std::size_t> (i)]
                = static_cast<float> (0.5 * std::sin (2.0 * kPi * frequency * i / kRate));

        for (int done = 0; done < total; done += 256)
            effect.process (left.data() + done, right.data() + done, std::min (256, total - done));

        double peak = 0.0;
        for (int i = total - 9600; i < total; ++i)
            peak = std::max (peak, static_cast<double> (std::abs (left[static_cast<std::size_t> (i)])));

        return peak / 0.5;
    }

    double db (double gain) { return 20.0 * std::log10 (gain); }

    double gainFor (fx::FilterType type, double cutoff, double resonance, double frequency)
    {
        fx::TrackFx effect;
        effect.prepare (kRate);
        fx::TrackFxParams params;
        params.filter.type = type;
        params.filter.cutoffHz = cutoff;
        params.filter.resonance = resonance;
        effect.set (params, true);
        return sineGain (effect, frequency);
    }

    double eqGainFor (int band, double frequency, double gainDb, double probe)
    {
        fx::TrackFx effect;
        effect.prepare (kRate);
        fx::TrackFxParams params;
        params.eq.bands[static_cast<std::size_t> (band)] = { frequency, gainDb };
        effect.set (params, true);
        return sineGain (effect, probe);
    }

    std::vector<float> noise (int total, std::uint32_t seed)
    {
        std::vector<float> out (static_cast<std::size_t> (total));
        for (auto& x : out)
        {
            seed = seed * 1664525u + 1013904223u;
            x = static_cast<float> (static_cast<double> (seed >> 8) / 16777216.0 - 0.5);
        }
        return out;
    }

    // Rendu de bruit à travers fx avec des réglages changés à des échantillons fixes, par blocs de
    // tailles données (coupés aussi aux changements, comme le fait le moteur aux trigs).
    std::vector<float> renderChanges (const std::vector<std::pair<int, fx::TrackFxParams>>& changes,
                                      const std::vector<int>& blockSizes, int total)
    {
        fx::TrackFx effect;
        effect.prepare (kRate);
        auto left = noise (total, 7u);
        auto right = noise (total, 11u);
        std::size_t change = 0, block = 0;

        for (int done = 0; done < total;)
        {
            while (change < changes.size() && changes[change].first == done)
            {
                effect.set (changes[change].second, change % 2 == 0);
                ++change;
            }

            int n = std::min (blockSizes[block++ % blockSizes.size()], total - done);
            if (change < changes.size())
                n = std::min (n, changes[change].first - done);

            effect.process (left.data() + done, right.data() + done, n);
            done += n;
        }

        left.insert (left.end(), right.begin(), right.end());
        return left;
    }
}

TEST_CASE ("Deterministic filter math matches the C library", "[core][fx]")
{
    for (double x = 0.0; x < 0.45 * kPi; x += 0.01)
        CHECK (fx::deterministicTan (x) == Catch::Approx (std::tan (x)).epsilon (1e-12));

    CHECK (fx::dbToGain (0.0) == 1.0);
    CHECK (fx::dbToGain (20.0) == Catch::Approx (10.0).epsilon (1e-12));
    CHECK (fx::dbToGain (-6.0) == Catch::Approx (std::pow (10.0, -0.3)).epsilon (1e-12));
    CHECK (fx::exp2Deterministic (3.0) == 8.0);
}

TEST_CASE ("Filter types shape the spectrum", "[core][fx][filter]")
{
    using fx::FilterType;

    CHECK (db (gainFor (FilterType::LowPass, 1000.0, 0.0, 100.0)) == Catch::Approx (0.0).margin (0.2));
    CHECK (db (gainFor (FilterType::LowPass, 1000.0, 0.0, 1000.0)) == Catch::Approx (-3.0).margin (0.3)); // Butterworth
    CHECK (db (gainFor (FilterType::LowPass, 1000.0, 0.0, 10000.0)) < -35.0);

    CHECK (db (gainFor (FilterType::HighPass, 1000.0, 0.0, 100.0)) < -35.0);
    CHECK (db (gainFor (FilterType::HighPass, 1000.0, 0.0, 10000.0)) == Catch::Approx (0.0).margin (0.3));

    CHECK (db (gainFor (FilterType::BandPass, 1000.0, 0.0, 1000.0)) == Catch::Approx (0.0).margin (0.2));
    CHECK (db (gainFor (FilterType::BandPass, 1000.0, 0.8, 1000.0)) == Catch::Approx (0.0).margin (0.2));
    CHECK (db (gainFor (FilterType::BandPass, 1000.0, 0.0, 100.0)) < -15.0);
    CHECK (db (gainFor (FilterType::BandPass, 1000.0, 0.0, 10000.0)) < -15.0);

    CHECK (db (gainFor (FilterType::Notch, 1000.0, 0.0, 1000.0)) < -30.0);
    CHECK (db (gainFor (FilterType::Notch, 1000.0, 0.0, 100.0)) == Catch::Approx (0.0).margin (0.3));

    // Résonance maximale : Q 20, bosse de +26 dB à la coupure.
    CHECK (db (gainFor (FilterType::LowPass, 1000.0, 1.0, 1000.0)) == Catch::Approx (26.0).margin (0.5));
}

TEST_CASE ("Eq bands boost and cut around their frequency", "[core][fx][eq]")
{
    CHECK (db (eqGainFor (0, 100.0, 12.0, 20.0)) == Catch::Approx (12.0).margin (1.0));
    CHECK (db (eqGainFor (0, 100.0, 12.0, 5000.0)) == Catch::Approx (0.0).margin (0.2));

    CHECK (db (eqGainFor (1, 1000.0, 12.0, 1000.0)) == Catch::Approx (12.0).margin (0.2));
    CHECK (db (eqGainFor (1, 1000.0, -12.0, 1000.0)) == Catch::Approx (-12.0).margin (0.2));
    CHECK (db (eqGainFor (1, 1000.0, 12.0, 50.0)) == Catch::Approx (0.0).margin (0.5));

    CHECK (db (eqGainFor (2, 4000.0, -12.0, 20000.0)) == Catch::Approx (-12.0).margin (1.0));
    CHECK (db (eqGainFor (2, 4000.0, -12.0, 100.0)) == Catch::Approx (0.0).margin (0.2));
}

TEST_CASE ("Filter envelope sweeps the cutoff and decays", "[core][fx][filter]")
{
    fx::TrackFx effect;
    effect.prepare (kRate);
    fx::TrackFxParams params;
    params.filter.type = fx::FilterType::LowPass;
    params.filter.cutoffHz = 100.0;
    params.filter.envDepth = 7.0; // 100 Hz -> 12.8 kHz au sommet
    params.filter.envDecayMs = 100.0;
    effect.set (params, true);

    const int total = 24000;
    std::vector<float> left (static_cast<std::size_t> (total)), right;
    for (int i = 0; i < total; ++i)
        left[static_cast<std::size_t> (i)] = static_cast<float> (0.5 * std::sin (2.0 * kPi * 3000.0 * i / kRate));
    right = left;

    effect.process (left.data(), right.data(), total);

    const auto peak = [&] (int from, int to)
    {
        float p = 0.0f;
        for (int i = from; i < to; ++i)
            p = std::max (p, std::abs (left[static_cast<std::size_t> (i)]));
        return p;
    };

    CHECK (peak (100, 600) > 0.4f);       // enveloppe en haut : le 3 kHz passe
    CHECK (peak (12000, 24000) < 0.01f);  // retombée à 100 Hz : coupé
    CHECK (effect.getFilter().envelopeLevel() == 0.0);
}

TEST_CASE ("Default track fx passes audio bit exact", "[core][fx]")
{
    fx::TrackFx effect;
    effect.prepare (kRate);
    effect.set (fx::TrackFxParams {}, true);
    REQUIRE (effect.isBypassed());

    auto left = noise (1000, 3u);
    auto right = noise (1000, 5u);
    const auto refLeft = left, refRight = right;
    effect.process (left.data(), right.data(), 1000);

    CHECK (left == refLeft);
    CHECK (right == refRight);
}

TEST_CASE ("Track fx returns to bypass after its fades", "[core][fx]")
{
    fx::TrackFx effect;
    effect.prepare (kRate);
    fx::TrackFxParams on;
    on.filter.type = fx::FilterType::HighPass;
    on.eq.bands[1].gainDb = 6.0;
    effect.set (on, true);
    CHECK_FALSE (effect.isBypassed());

    auto left = noise (400, 3u), right = noise (400, 5u);
    effect.process (left.data(), right.data(), 400);
    effect.set (fx::TrackFxParams {}, false);
    CHECK_FALSE (effect.isBypassed()); // fondus de 2 ms en cours

    effect.process (left.data(), right.data(), 95);
    CHECK_FALSE (effect.isBypassed());
    effect.process (left.data(), right.data(), 1);
    CHECK (effect.isBypassed());
}

TEST_CASE ("Track fx render does not depend on block size", "[core][fx]")
{
    fx::TrackFxParams a;
    a.filter.type = fx::FilterType::LowPass;
    a.filter.cutoffHz = 400.0;
    a.filter.resonance = 0.7;
    a.filter.envDepth = 5.0;
    a.filter.envAttackMs = 3.0;
    a.filter.envDecayMs = 40.0;
    a.eq.bands[0].gainDb = 6.0;

    auto b = a; // changement de type et de coupure pendant la note (trig Lock)
    b.filter.type = fx::FilterType::BandPass;
    b.filter.cutoffHz = 2000.0;
    b.eq.bands[2] = { 5000.0, -9.0 };

    auto c = b; // retour à Off : le filtre se tait au milieu d'un bloc
    c.filter.type = fx::FilterType::Off;
    c.eq = {};

    const std::vector<std::pair<int, fx::TrackFxParams>> changes { { 0, a }, { 3001, b }, { 7013, c }, { 9000, a } };
    const auto reference = renderChanges (changes, { 1 }, 12000);

    CHECK (renderChanges (changes, { 512 }, 12000) == reference);
    CHECK (renderChanges (changes, { 37, 128, 3, 1000 }, 12000) == reference);
}

TEST_CASE ("Track fx processes without allocating", "[core][fx][realtime]")
{
    fx::TrackFx effect;
    effect.prepare (kRate);
    auto left = noise (512, 3u), right = noise (512, 5u);

    fx::TrackFxParams params;
    params.filter.type = fx::FilterType::Notch;
    params.filter.envDepth = -3.0;
    params.eq.bands[0].gainDb = 4.0;
    params.eq.bands[2].gainDb = -4.0;

    test::ScopedAllocationCounter counter;

    for (int block = 0; block < 20; ++block)
    {
        params.filter.cutoffHz = 200.0 + 100.0 * block;
        effect.set (params, block % 4 == 0);
        effect.process (left.data(), right.data(), 512);
    }

    CHECK (counter.allocations() == 0);
}
