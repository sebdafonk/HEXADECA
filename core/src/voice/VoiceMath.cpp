#include <decatrack/core/voice/VoiceMath.h>

#include <cmath>
#include <limits>

namespace decatrack::voice
{
    namespace
    {
        constexpr double kLn2 = 0.69314718055994530942;
        constexpr double kQuarterPi = 0.78539816339744830962;

        // 2^(n/12) pour n = 0..11.
        constexpr double kSemitones[12] = {
            1.0, 1.0594630943592953, 1.122462048309373, 1.189207115002721,
            1.2599210498948732, 1.3348398541700344, 1.4142135623730951, 1.4983070768766815,
            1.5874010519681994, 1.681792830507429, 1.7817974362806785, 1.887748625363387,
        };
    }

    double deterministicExp (double x) noexcept
    {
        if (x != x)
            return x;

        if (x < -745.0)
            return 0.0;

        if (x > 709.0)
            return std::numeric_limits<double>::infinity();

        const double k = std::floor (x / kLn2 + 0.5);
        const double r = x - k * kLn2; // |r| <= ~0.35

        double term = 1.0;
        double sum = 1.0;

        for (int i = 1; i <= 18; ++i)
        {
            term *= r / static_cast<double> (i);
            sum += term;
        }

        return std::ldexp (sum, static_cast<int> (k));
    }

    double deterministicSin (double x) noexcept
    {
        // sin x = x - x^3/3! + x^5/5! ... ; à pi/2, le terme 23 vaut ~1e-18.
        const double x2 = x * x;
        double term = x;
        double sum = x;

        for (int n = 1; n <= 11; ++n)
        {
            term *= -x2 / static_cast<double> ((2 * n) * (2 * n + 1));
            sum += term;
        }

        return sum;
    }

    double semitoneRatio (double semitones) noexcept
    {
        if (! std::isfinite (semitones))
            return 1.0;

        const double whole = std::floor (semitones);
        const double fraction = semitones - whole;

        auto octaves = static_cast<int> (std::floor (whole / 12.0));
        const auto rest = static_cast<int> (whole - 12.0 * octaves); // 0..11

        double ratio = std::ldexp (kSemitones[rest], octaves);

        if (fraction != 0.0)
            ratio *= deterministicExp (fraction / 12.0 * kLn2);

        return ratio;
    }

    PanGains constantPowerPan (float pan) noexcept
    {
        const double p = pan != pan ? 0.0 : (pan < -1.0f ? -1.0 : (pan > 1.0f ? 1.0 : static_cast<double> (pan)));

        // cos ((p + 1) pi/4) = sin ((1 - p) pi/4) : les deux extrêmes tombent exactement sur 0.
        return { static_cast<float> (deterministicSin ((1.0 - p) * kQuarterPi)),
                 static_cast<float> (deterministicSin ((1.0 + p) * kQuarterPi)) };
    }

    std::int64_t msToSamples (double milliseconds, double sampleRate) noexcept
    {
        if (! (milliseconds > 0.0) || ! (sampleRate > 0.0))
            return 0;

        return static_cast<std::int64_t> (std::llround (milliseconds * 0.001 * sampleRate));
    }
}
