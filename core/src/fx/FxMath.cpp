#include <decatrack/core/fx/FxMath.h>
#include <decatrack/core/fx/Svf.h>

#include <algorithm>
#include <cmath>

namespace decatrack::fx
{
    namespace
    {
        constexpr double kHalfPi = 1.57079632679489661923;
        constexpr double kTwoPi = 6.28318530717958647693;
        constexpr double kSqrtHalf = 0.70710678118654752440;
        constexpr double kTwoOverLn2 = 2.88539008177792681472; // 2 / ln 2
    }

    double log2Deterministic (double x) noexcept
    {
        if (! (x > 0.0))
            return -1074.0;

        int exponent = 0;
        double m = std::frexp (x, &exponent); // x = m 2^e, m dans [0.5, 1) : exact

        if (m < kSqrtHalf)
        {
            m *= 2.0;
            --exponent;
        }

        // ln m = 2 atanh s, s = (m - 1) / (m + 1), |s| < 0.172.
        const double s = (m - 1.0) / (m + 1.0);
        const double s2 = s * s;
        double term = s;
        double sum = 0.0;

        for (int n = 1; n <= 41; n += 2)
        {
            sum += term / static_cast<double> (n);
            term *= s2;
        }

        return static_cast<double> (exponent) + kTwoOverLn2 * sum;
    }

    double sinCycle (double p) noexcept
    {
        const double q = (p - std::floor (p)) * 4.0;
        const double quadrant = std::floor (q);
        const double r = q - quadrant;

        switch (static_cast<int> (quadrant))
        {
            case 0:  return voice::deterministicSin (r * kHalfPi);
            case 1:  return voice::deterministicSin ((1.0 - r) * kHalfPi);
            case 2:  return -voice::deterministicSin (r * kHalfPi);
            case 3:  return -voice::deterministicSin ((1.0 - r) * kHalfPi);
            default: return 0.0;
        }
    }

    double expMap (double minValue, double maxValue, double k) noexcept
    {
        if (k <= 0.0)
            return minValue;

        if (k >= 1.0)
            return maxValue;

        return minValue * exp2Deterministic (k * log2Deterministic (maxValue / minValue));
    }

    double softClip (double x) noexcept
    {
        if (x >= 3.0)
            return 1.0;

        if (x <= -3.0)
            return -1.0;

        const double x2 = x * x;
        return x * (27.0 + x2) / (27.0 + 9.0 * x2);
    }

    double onePoleCoefficient (double frequency, double sampleRate) noexcept
    {
        const double f = std::clamp (frequency, 0.0, kMaxFrequencyRatio * sampleRate);
        return 1.0 - voice::deterministicExp (-kTwoPi * f / sampleRate);
    }

    double smoothingCoefficient (double seconds, double sampleRate) noexcept
    {
        const double samples = seconds * sampleRate;
        return samples <= 1.0 ? 1.0 : 1.0 - voice::deterministicExp (-1.0 / samples);
    }

    void DelayLine::prepare (int maxDelaySamples)
    {
        size = 8;

        while (size < maxDelaySamples + 4)
            size *= 2;

        mask = size - 1;
        buffer.assign (static_cast<std::size_t> (size), 0.0f);
        write = 0;
    }

    void DelayLine::clear() noexcept
    {
        std::fill (buffer.begin(), buffer.end(), 0.0f);
        write = 0;
    }

    double DelayLine::read (double delay) const noexcept
    {
        const double d = std::clamp (delay, 2.0, static_cast<double> (maxDelay()));
        const double whole = std::floor (d);
        const auto i = static_cast<int> (whole);
        const auto t = static_cast<float> (d - whole);
        return voice::hermite (at (i - 1), at (i), at (i + 1), at (i + 2), t);
    }
}
