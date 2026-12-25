#include <decatrack/core/fx/Svf.h>
#include <decatrack/core/voice/VoiceMath.h>

#include <cmath>

namespace decatrack::fx
{
    namespace
    {
        constexpr double kPi = 3.14159265358979323846;
        constexpr double kHalfPi = 1.57079632679489661923;
        constexpr double kLog2Of10 = 3.32192809488736234787;
        constexpr double kShelfQ = 0.70710678118654752440;
    }

    double deterministicTan (double x) noexcept
    {
        x = x < 0.0 ? 0.0 : (x > kMaxFrequencyRatio * kPi ? kMaxFrequencyRatio * kPi : x);
        return voice::deterministicSin (x) / voice::deterministicSin (kHalfPi - x);
    }

    double exp2Deterministic (double x) noexcept
    {
        return voice::semitoneRatio (x * 12.0);
    }

    double dbToGain (double db) noexcept
    {
        return db == 0.0 ? 1.0 : exp2Deterministic (db / 20.0 * kLog2Of10);
    }

    double svfG (double frequency, double sampleRate) noexcept
    {
        const double top = kMaxFrequencyRatio * sampleRate;
        const double f = frequency != frequency ? top : (frequency < kMinFrequency ? kMinFrequency : (frequency > top ? top : frequency));
        return deterministicTan (kPi * f / sampleRate);
    }

    SvfCoefficients bellCoefficients (double frequency, double gainDb, double q, double sampleRate) noexcept
    {
        const double a = dbToGain (gainDb * 0.5);
        SvfCoefficients c;
        c.setCore (svfG (frequency, sampleRate), 1.0 / (q * a));
        c.m0 = 1.0;
        c.m1 = c.k * (a * a - 1.0);
        c.m2 = 0.0;
        return c;
    }

    SvfCoefficients lowShelfCoefficients (double frequency, double gainDb, double sampleRate) noexcept
    {
        const double a = dbToGain (gainDb * 0.5);
        SvfCoefficients c;
        c.setCore (svfG (frequency, sampleRate) / std::sqrt (a), 1.0 / kShelfQ);
        c.m0 = 1.0;
        c.m1 = c.k * (a - 1.0);
        c.m2 = a * a - 1.0;
        return c;
    }

    SvfCoefficients highShelfCoefficients (double frequency, double gainDb, double sampleRate) noexcept
    {
        const double a = dbToGain (gainDb * 0.5);
        SvfCoefficients c;
        c.setCore (svfG (frequency, sampleRate) * std::sqrt (a), 1.0 / kShelfQ);
        c.m0 = a * a;
        c.m1 = c.k * (1.0 - a) * a;
        c.m2 = 1.0 - a * a;
        return c;
    }
}
