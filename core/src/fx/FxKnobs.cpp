#include <decatrack/core/fx/FxKnobs.h>
#include <decatrack/core/fx/FxMath.h>
#include <decatrack/core/fx/Svf.h>

#include <cmath>

namespace decatrack::fx
{
    namespace
    {
        constexpr FxKnobInfo kUnused { nullptr, 0.5 };

        constexpr FxKnobInfo kKnobs[kNumFxTypes][kFxKnobs] = {
            { kUnused, kUnused, kUnused, kUnused, kUnused, kUnused }, // Off
            { { "TIME", 0.5 }, { "FB", 0.4 }, { "TONE", 0.75 }, { "SYNC", 1.0 }, { "PING", 0.0 }, { "MIX", 0.3 } },
            { { "DCAY", 0.5 }, { "PRE", 0.08 }, { "DAMP", 0.4 }, { "LOWC", 0.2 }, { "WDTH", 1.0 }, { "MIX", 0.3 } },
            { { "DEPT", 0.5 }, { "SPD", 0.35 }, { "DLY", 0.4 }, { "FB", 0.5 }, { "WDTH", 0.5 }, { "MIX", 0.5 } },
            { { "DEPT", 0.6 }, { "SPD", 0.3 }, { "FREQ", 0.5 }, { "FB", 0.7 }, { "WDTH", 0.25 }, { "MIX", 0.5 } },
            { { "DEPT", 0.6 }, { "SPD", 0.25 }, { "DLY", 0.4 }, { "FB", 0.75 }, { "WDTH", 0.25 }, { "MIX", 0.5 } },
            { { "THR", 0.7 }, { "RAT", 0.5 }, { "ATK", 0.4 }, { "REL", 0.5 }, { "GAIN", 0.15 }, { "MIX", 1.0 } },
            { { "BITS", 0.5 }, { "SRAT", 0.3 }, { "DRIV", 0.2 }, { "TONE", 1.0 }, kUnused, { "MIX", 1.0 } },
            { { "WDTH", 0.75 }, { "HAAS", 0.6 }, { "MONO", 0.0 }, { "GAIN", 0.5 }, kUnused, kUnused },
            { kUnused, kUnused, kUnused, kUnused, kUnused, kUnused }, // FILTER (liste de FX1)
            { kUnused, kUnused, kUnused, kUnused, kUnused, kUnused }, // EQ (liste de FX1)
            { { "LSF", 0.5 }, kUnused, { "HSF", 0.5 }, { "LOWG", 0.5 }, { "MIDG", 0.5 }, { "HIG", 0.5 } },
            { { "PTCH", 0.25 }, { "TUNE", 0.5 }, { "LP", 1.0 }, { "FB", 0.75 }, kUnused, { "MIX", 1.0 } },
        };

        constexpr const char* kTypeNames[kNumFxTypes] = { "OFF", "DLY", "REV", "CHO", "PHS", "FLG", "CMP", "LOFI", "SPAT", "-", "-", "DJEQ", "COMB" };

        // Divisions du delay synchronisé, en noires.
        constexpr double kDivisions[knobs::kNumDelayDivisions] = {
            0.125, 1.0 / 6.0, 0.25, 1.0 / 3.0, 0.375, 0.5, 2.0 / 3.0, 0.75, 1.0, 4.0 / 3.0, 1.5, 2.0, 3.0, 4.0,
        };

        constexpr const char* kDivisionNames[knobs::kNumDelayDivisions] = {
            "1/32", "1/16T", "1/16", "1/8T", "1/16D", "1/8", "1/4T", "1/8D", "1/4", "1/2T", "1/4D", "1/2", "1/2D", "1 BAR",
        };
    }

    FxType fxTypeFromValue (double value) noexcept
    {
        const int i = static_cast<int> (std::floor (value + 0.5));
        return isFxTypeValue (i) ? static_cast<FxType> (i) : FxType::Off;
    }

    const char* fxTypeName (FxType type) noexcept
    {
        return kTypeNames[static_cast<int> (type)];
    }

    const FxKnobInfo& fxKnobInfo (FxType type, int knob) noexcept
    {
        const int k = knob < 0 ? 0 : (knob >= kFxKnobs ? kFxKnobs - 1 : knob);
        return kKnobs[static_cast<int> (type)][k];
    }

    FxKnobValues fxDefaultKnobs (FxType type) noexcept
    {
        FxKnobValues values {};

        for (int k = 0; k < kFxKnobs; ++k)
            values[static_cast<std::size_t> (k)] = fxKnobInfo (type, k).defaultValue;

        return values;
    }

    namespace knobs
    {
        int delayDivision (double k) noexcept
        {
            const auto i = static_cast<int> (std::floor (k * kNumDelayDivisions));
            return i < 0 ? 0 : (i >= kNumDelayDivisions ? kNumDelayDivisions - 1 : i);
        }

        double delayDivisionQuarters (int division) noexcept { return kDivisions[division]; }
        const char* delayDivisionName (int division) noexcept { return kDivisionNames[division]; }
        double delayFreeMs (double k) noexcept { return expMap (1.0, 2000.0, k); }
        double toneHz (double k) noexcept { return expMap (500.0, 20000.0, k); }

        double reverbDecaySeconds (double k) noexcept { return expMap (0.2, 20.0, k); }
        double reverbDampHz (double k) noexcept { return expMap (20000.0, 1000.0, k); }
        double reverbLowCutHz (double k) noexcept { return expMap (20.0, 1000.0, k); }

        double modSpeedHz (double k) noexcept { return expMap (0.02, 10.0, k); }
        double chorusDelayMs (double k) noexcept { return expMap (5.0, 30.0, k); }
        double flangerDelayMs (double k) noexcept { return expMap (0.2, 10.0, k); }
        double phaserCenterHz (double k) noexcept { return expMap (100.0, 4000.0, k); }

        double compRatio (double k) noexcept { return expMap (1.0, 20.0, k); }
        double compAttackMs (double k) noexcept { return expMap (0.1, 100.0, k); }
        double compReleaseMs (double k) noexcept { return expMap (10.0, 2000.0, k); }

        int lofiBits (double k) noexcept
        {
            const auto bits = 24 - static_cast<int> (std::floor (k * 22.0 + 0.5));
            return bits < 2 ? 2 : (bits > 24 ? 24 : bits);
        }

        double lofiRateRatio (double k) noexcept { return expMap (1.0, 1.0 / 128.0, k); }

        double spatialMonoHz (double k) noexcept { return k <= 0.0 ? 0.0 : expMap (20.0, 500.0, k); }

        double djLowHz (double k) noexcept { return expMap (40.0, 1000.0, k); }
        double djHighHz (double k) noexcept { return expMap (1000.0, 16000.0, k); }

        double djGain (double k) noexcept
        {
            if (k < 0.5) // loi au carré : -12 dB au quart, rien à zéro
                return 4.0 * k * k;

            return dbToGain ((k - 0.5) * 24.0);
        }

        int combNote (double pitch) noexcept { return 24 + static_cast<int> (std::floor (pitch * 96.0 + 0.5)); }

        double combHz (double pitch, double tune) noexcept
        {
            const double semitones = combNote (pitch) + (2.0 * tune - 1.0) * 2.0 - 69.0;
            return 440.0 * exp2Deterministic (semitones / 12.0);
        }
    }
}
