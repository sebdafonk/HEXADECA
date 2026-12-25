#include <decatrack/core/fx/ColorFx.h>
#include <decatrack/core/fx/FxKnobs.h>
#include <decatrack/core/fx/Svf.h>

#include <algorithm>
#include <cmath>

namespace decatrack::fx
{
    namespace
    {
        constexpr double kMaxHaasMs = 30.0;

        // Coefficient d'un lissage exponentiel de constante de temps ms.
        double timeCoefficient (double ms, double sampleRate) noexcept
        {
            return smoothingCoefficient (ms / 1000.0, sampleRate);
        }
    }

    // ---- Compresseur -------------------------------------------------------------------------

    void CompFx::prepare (double sampleRate)
    {
        tail = static_cast<int> (0.05 * sampleRate);
        reset();
    }

    void CompFx::setKnobs (const FxKnobValues& k, const FxContext& context) noexcept
    {
        threshold = dbToGain (knobs::compThresholdDb (k[0]));
        exponent = 1.0 / knobs::compRatio (k[1]) - 1.0;
        attack = timeCoefficient (knobs::compAttackMs (k[2]), context.sampleRate);
        const double releaseMs = knobs::compReleaseMs (k[3]);
        release = timeCoefficient (releaseMs, context.sampleRate);
        makeup = dbToGain (knobs::compMakeupDb (k[4]));
        mix = std::clamp (k[5], 0.0, 1.0);
        tail = static_cast<int> (10.0 * releaseMs * context.sampleRate / 1000.0); // détecteur retombé à e^-10
    }

    void CompFx::process (double& left, double& right) noexcept
    {
        const double peak = std::max (std::abs (left), std::abs (right));
        envelope = flush (envelope + (peak > envelope ? attack : release) * (peak - envelope));

        const double gain = envelope > threshold && exponent != 0.0
                              ? exp2Deterministic (exponent * log2Deterministic (envelope / threshold))
                              : 1.0;
        lastGain = gain;
        left = wetDry (left, left * gain * makeup, mix);
        right = wetDry (right, right * gain * makeup, mix);
    }

    // ---- Lo-fi -------------------------------------------------------------------------------

    void LofiFx::prepare (double sampleRate)
    {
        tail = static_cast<int> (0.05 * sampleRate);
        reset();
    }

    void LofiFx::reset() noexcept
    {
        toneL.reset();
        toneR.reset();
        heldL = heldR = 0.0;
        holdPhase = 1.0;
    }

    void LofiFx::setKnobs (const FxKnobValues& k, const FxContext& context) noexcept
    {
        steps = std::ldexp (1.0, knobs::lofiBits (k[0]) - 1); // exact
        rate = knobs::lofiRateRatio (k[1]);
        const double d = std::clamp (k[2], 0.0, 1.0);
        drive = dbToGain (knobs::lofiDriveDb (d));
        driveAmount = std::min (1.0, 4.0 * d);
        toneCoefficient = onePoleCoefficient (knobs::toneHz (k[3]), context.sampleRate);
        mix = std::clamp (k[5], 0.0, 1.0);
    }

    double LofiFx::crush (double x) const noexcept
    {
        const double driven = x + driveAmount * (softClip (drive * x) - x);
        return std::floor (driven * steps + 0.5) / steps;
    }

    void LofiFx::process (double& left, double& right) noexcept
    {
        holdPhase += rate;

        if (holdPhase >= 1.0) // nouvel échantillon pris (à chaque échantillon quand rate = 1)
        {
            holdPhase -= 1.0;
            heldL = crush (left);
            heldR = crush (right);
        }

        left = wetDry (left, toneL.lowPass (heldL, toneCoefficient), mix);
        right = wetDry (right, toneR.lowPass (heldR, toneCoefficient), mix);
    }

    // ---- Spatializer -------------------------------------------------------------------------

    void SpatialFx::prepare (double sampleRate)
    {
        const int frames = static_cast<int> (std::ceil (kMaxHaasMs * sampleRate / 1000.0)) + 2;
        lineL.prepare (frames);
        lineR.prepare (frames);
        reset();
    }

    void SpatialFx::reset() noexcept
    {
        lineL.clear();
        lineR.clear();
        sideLow.reset();
    }

    void SpatialFx::setKnobs (const FxKnobValues& k, const FxContext& context) noexcept
    {
        width = knobs::spatialWidth (std::clamp (k[0], 0.0, 1.0));
        const double haas = knobs::spatialHaasMs (std::clamp (k[1], 0.0, 1.0)) * context.sampleRate / 1000.0;
        delayL = 2.0 + std::max (0.0, -haas);
        delayR = 2.0 + std::max (0.0, haas);
        const double monoHz = knobs::spatialMonoHz (k[2]);
        mono = monoHz > 0.0;
        monoCoefficient = onePoleCoefficient (monoHz, context.sampleRate);
        gain = dbToGain (knobs::spatialGainDb (std::clamp (k[3], 0.0, 1.0)));
    }

    void SpatialFx::process (double& left, double& right) noexcept
    {
        lineL.push (left);
        lineR.push (right);
        const double l = lineL.read (delayL);
        const double r = lineR.read (delayR);

        const double mid = 0.5 * (l + r);
        double side = 0.5 * (l - r);

        if (mono)
            side -= sideLow.lowPass (side, monoCoefficient);

        side *= width;
        left = (mid + side) * gain;
        right = (mid - side) * gain;
    }
}
