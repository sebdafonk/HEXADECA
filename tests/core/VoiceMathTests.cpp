#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <decatrack/core/voice/AdsrEnvelope.h>
#include <decatrack/core/voice/VoiceMath.h>

#include <cmath>
#include <vector>

using namespace decatrack::voice;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

TEST_CASE ("Deterministic exp and sin match the C library", "[core][voice][math]")
{
    for (double x = -40.0; x <= 40.0; x += 0.37)
        REQUIRE_THAT (deterministicExp (x), WithinRel (std::exp (x), 1e-14));

    CHECK (deterministicExp (0.0) == 1.0);
    CHECK (deterministicExp (-1000.0) == 0.0);

    for (double x = 0.0; x <= 1.5707963267948966; x += 0.01)
        REQUIRE_THAT (deterministicSin (x), WithinAbs (std::sin (x), 1e-15));

    CHECK (deterministicSin (0.0) == 0.0);
}

TEST_CASE ("Semitone ratio is exact on octaves and matches pow elsewhere", "[core][voice][math]")
{
    CHECK (semitoneRatio (0.0) == 1.0);
    CHECK (semitoneRatio (12.0) == 2.0);
    CHECK (semitoneRatio (-12.0) == 0.5);
    CHECK (semitoneRatio (24.0) == 4.0);
    CHECK (semitoneRatio (-24.0) == 0.25);

    for (const double s : { 7.0, -1.0, -25.0, 0.5, -0.25, 13.37, -23.9 })
        CHECK_THAT (semitoneRatio (s), WithinRel (std::pow (2.0, s / 12.0), 1e-14));
}

TEST_CASE ("Pan law is constant power with exact extremes", "[core][voice][math]")
{
    const auto hardLeft = constantPowerPan (-1.0f);
    CHECK (hardLeft.left == 1.0f);
    CHECK (hardLeft.right == 0.0f);

    const auto hardRight = constantPowerPan (1.0f);
    CHECK (hardRight.left == 0.0f);
    CHECK (hardRight.right == 1.0f);

    const auto centre = constantPowerPan (0.0f);
    CHECK (centre.left == centre.right);
    CHECK_THAT (centre.left, WithinAbs (0.70710678f, 1e-7f));

    for (float p = -1.0f; p <= 1.0f; p += 0.125f)
    {
        const auto g = constantPowerPan (p);
        const double power = static_cast<double> (g.left) * g.left + static_cast<double> (g.right) * g.right;
        CHECK_THAT (power, WithinAbs (1.0, 1e-6));

        const auto mirror = constantPowerPan (-p);
        CHECK (mirror.left == g.right);
        CHECK (mirror.right == g.left);
    }

    CHECK (constantPowerPan (-5.0f).left == 1.0f); // borné
}

TEST_CASE ("Hermite interpolation hits frames and reproduces lines", "[core][voice][math]")
{
    CHECK (hermite (0.3f, -0.7f, 0.2f, 0.9f, 0.0f) == -0.7f);

    // Droite y = 2 + 3k : l'interpolation la suit exactement (à l'arrondi près).
    for (float t = 0.0f; t < 1.0f; t += 0.0625f)
        CHECK_THAT (hermite (-1.0f, 2.0f, 5.0f, 8.0f, t), WithinAbs (2.0f + 3.0f * t, 1e-6f));

    CHECK (msToSamples (10.0, 48000.0) == 480);
    CHECK (msToSamples (0.0, 48000.0) == 0);
    CHECK (msToSamples (-3.0, 48000.0) == 0);
}

namespace
{
    std::vector<double> run (AdsrEnvelope& env, int count)
    {
        std::vector<double> values;

        for (int i = 0; i < count; ++i)
            values.push_back (env.next());

        return values;
    }
}

TEST_CASE ("ADSR attack is a linear ramp and decay lands on sustain", "[core][voice][adsr]")
{
    AdsrEnvelope env;
    env.start ({ 100, 400, 0.25, 200 }, 96);

    const auto attack = run (env, 100);

    for (int n = 0; n < 100; ++n)
        REQUIRE (attack[static_cast<std::size_t> (n)] == n / 100.0);

    CHECK (env.stage() == AdsrEnvelope::Stage::Decay);

    const auto decay = run (env, 400);
    CHECK (decay.front() == 1.0);

    for (std::size_t n = 1; n < decay.size(); ++n)
        REQUIRE (decay[n] < decay[n - 1]);

    // Courbe exponentielle : à mi-parcours, déjà bien en dessous de la droite (0.625).
    CHECK (decay[200] < 0.4);
    CHECK (decay.back() > 0.25);

    CHECK (env.stage() == AdsrEnvelope::Stage::Sustain);
    const auto sustain = run (env, 1000);

    for (const double v : sustain)
        REQUIRE (v == 0.25);
}

TEST_CASE ("ADSR release reaches zero exactly at its end time", "[core][voice][adsr]")
{
    AdsrEnvelope env;
    env.start ({ 0, 0, 1.0, 300 }, 96);

    CHECK (env.next() == 1.0); // attaque nulle : niveau plein dès le premier échantillon
    run (env, 50);

    env.noteOff();
    const auto release = run (env, 300);
    CHECK (release.front() == 1.0);

    for (std::size_t n = 1; n < release.size(); ++n)
        REQUIRE (release[n] < release[n - 1]);

    CHECK (release.back() > 0.0);
    CHECK (env.currentLevel() == 0.0);
    CHECK_FALSE (env.isActive());
}

TEST_CASE ("ADSR note off during attack continues from the current level", "[core][voice][adsr]")
{
    AdsrEnvelope env;
    env.start ({ 1000, 0, 1.0, 500 }, 96);

    const auto attack = run (env, 300);
    const double reached = env.currentLevel();
    CHECK (reached == 300.0 / 1000.0);

    env.noteOff();
    CHECK (env.next() == reached); // aucun saut
    CHECK (env.currentLevel() < reached);
    CHECK (attack.back() < reached);
}

TEST_CASE ("ADSR enforces the declick minimum on decay and release", "[core][voice][adsr]")
{
    AdsrEnvelope env;
    env.start ({ 0, 0, 0.5, 0 }, 96);

    int decaySamples = 0;

    while (env.stage() == AdsrEnvelope::Stage::Decay)
    {
        env.next();
        ++decaySamples;
    }

    CHECK (decaySamples == 96);

    env.noteOff();
    int releaseSamples = 0;

    while (env.isActive())
    {
        env.next();
        ++releaseSamples;
    }

    CHECK (releaseSamples == 96);
}
