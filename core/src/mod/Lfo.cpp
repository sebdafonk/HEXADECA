#include <decatrack/core/mod/Lfo.h>
#include <decatrack/core/voice/VoiceMath.h>

#include <cmath>

namespace decatrack::mod
{
    namespace
    {
        constexpr double kHalfPi = 1.57079632679489661923;

        std::uint64_t mix (std::uint64_t x) noexcept // splitmix64
        {
            x += 0x9e3779b97f4a7c15ull;
            x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
            x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
            return x ^ (x >> 31);
        }

        double randomBipolar (std::uint64_t key) noexcept
        {
            return static_cast<double> (mix (key) >> 11) * (2.0 / 9007199254740992.0) - 1.0;
        }

        double sineCycle (double p) noexcept
        {
            const double q = p * 4.0;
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
    }

    double lfoCyclesPerQuarter (double speed, int mult) noexcept
    {
        const int m = mult < 0 ? 0 : (mult >= kNumLfoMults ? kNumLfoMults - 1 : mult);
        return speed * static_cast<double> (lfoMultFactor (m)) / 512.0;
    }

    double lfoDestSpan (LfoDest dest) noexcept
    {
        switch (dest)
        {
            case LfoDest::Pitch:      return 24.0;
            case LfoDest::Volume:     return 0.5;
            case LfoDest::Pan:        return 1.0;
            case LfoDest::FilterFreq: return 5.0;
            case LfoDest::FilterReso: return 0.5;
            case LfoDest::FilterEnv:  return 8.0;
            case LfoDest::EqLowGain:
            case LfoDest::EqMidGain:
            case LfoDest::EqHighGain: return 18.0;
            case LfoDest::Start:
            case LfoDest::Length:     return 0.5;
            case LfoDest::Rate:       return 2.0;
            case LfoDest::Off:        return 0.0;
            default:                  break;
        }

        return static_cast<int> (dest) >= static_cast<int> (LfoDest::Fx1A) && static_cast<int> (dest) < kNumLfoDests ? 0.5 : 0.0;
    }

    double lfoWaveValue (LfoWave wave, double p, std::uint64_t randomKey, const LfoDesign& design) noexcept
    {
        switch (wave)
        {
            case LfoWave::Triangle: return p < 0.25 ? 4.0 * p : (p < 0.75 ? 2.0 - 4.0 * p : 4.0 * p - 4.0);
            case LfoWave::Sine:     return sineCycle (p);
            case LfoWave::Square:   return p < 0.5 ? 1.0 : -1.0;
            case LfoWave::Saw:      return 2.0 * p - 1.0;
            case LfoWave::Exp:
            {
                constexpr double kCurve = 4.0;
                const double floorValue = voice::deterministicExp (-kCurve);
                return (voice::deterministicExp (-kCurve * p) - floorValue) / (1.0 - floorValue);
            }
            case LfoWave::Ramp:     return 1.0 - p;
            case LfoWave::Random:   return randomBipolar (randomKey);
            case LfoWave::Design:
            {
                const auto step = static_cast<int> (std::floor (p * model::kLfoDesignSteps));
                const int s = step < 0 ? 0 : (step >= model::kLfoDesignSteps ? model::kLfoDesignSteps - 1 : step);
                return design[static_cast<std::size_t> (s)];
            }
        }

        return 0.0;
    }

    void Lfo::reset (std::uint64_t newSeed) noexcept
    {
        current = {};
        seed = newSeed;
        trigKey = 0;
        refSample = 0;
        refCycles = 0.0;
        refIncrement = 0.0;
        held = 0.0;
    }

    double Lfo::increment (const LfoTime& t) const noexcept
    {
        const double bpm = lfoMultIsFixed (current.mult) ? kLfoFixedBpm : t.bpm;
        return t.sampleRate > 0.0 ? lfoCyclesPerQuarter (current.speed, current.mult) * bpm / (60.0 * t.sampleRate) : 0.0;
    }

    double Lfo::elapsed (const LfoTime& t) const noexcept
    {
        return refCycles + static_cast<double> (t.sample - refSample) * refIncrement;
    }

    double Lfo::freeCycles (const LfoTime& t) const noexcept
    {
        if (lfoMultIsFixed (current.mult))
            return static_cast<double> (t.sample) * increment (t);

        return t.ppq * lfoCyclesPerQuarter (current.speed, current.mult);
    }

    void Lfo::anchor (const LfoTime& now) noexcept
    {
        const double newIncrement = increment (now);

        if (newIncrement == refIncrement)
            return;

        refCycles = elapsed (now);
        refSample = now.sample;
        refIncrement = newIncrement;
    }

    void Lfo::set (const LfoSettings& settings, const LfoTime& now) noexcept
    {
        current = settings;
        anchor (now);
    }

    void Lfo::retime (const LfoTime& now) noexcept { anchor (now); }

    void Lfo::trigger (const LfoTime& now, std::uint64_t key, const LfoDesign& design) noexcept
    {
        if (current.trig == LfoTrigMode::Hold)
        {
            held = freeValue (now, design);
            return;
        }

        trigKey = key;
        refSample = now.sample;
        refCycles = 0.0;
        refIncrement = increment (now);
    }

    double Lfo::shape (double phase, bool endOfCycle, std::uint64_t key, const LfoDesign& design) const noexcept
    {
        // Fin d'un cycle (ONE, HALF) : p = 1 plutôt que 0 du cycle suivant.
        const double cycle = endOfCycle ? std::ceil (phase) - 1.0 : std::floor (phase);
        const double p = phase - cycle;
        const auto cycleKey = static_cast<std::uint64_t> (static_cast<std::int64_t> (cycle));
        return lfoWaveValue (current.wave, p, mix (key ^ mix (cycleKey)), design);
    }

    double Lfo::freeValue (const LfoTime& t, const LfoDesign& design) const noexcept
    {
        return shape (current.phase + freeCycles (t), false, seed, design);
    }

    double Lfo::value (const LfoTime& t, const LfoDesign& design) const noexcept
    {
        switch (current.trig)
        {
            case LfoTrigMode::Free: return freeValue (t, design);
            case LfoTrigMode::Hold: return held; // prise au dernier trig (0 avant le premier)
            case LfoTrigMode::Trig:
                return shape (current.phase + elapsed (t), false, seed ^ mix (trigKey), design);
            case LfoTrigMode::One:
            case LfoTrigMode::Half:
            {
                const double limit = current.trig == LfoTrigMode::One ? 1.0 : 0.5;
                const double e = elapsed (t);
                const auto key = seed ^ mix (trigKey);

                if (e >= limit)
                    return shape (current.phase + limit, true, key, design);

                if (e <= -limit)
                    return shape (current.phase - limit, false, key, design);

                return shape (current.phase + e, false, key, design);
            }
        }

        return 0.0;
    }
}
