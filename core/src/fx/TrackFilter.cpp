#include <decatrack/core/fx/TrackFilter.h>
#include <decatrack/core/voice/VoiceMath.h>

#include <algorithm>

namespace decatrack::fx
{
    namespace
    {
        constexpr double kSqrt2 = 1.41421356237309504880;
        constexpr double kMinDamping = 0.05; // Q 20 à résonance 1

        double damping (double resonance) noexcept
        {
            const double r = std::clamp (resonance, 0.0, 1.0);
            return kSqrt2 * (1.0 - r) + kMinDamping * r;
        }
    }

    void TrackFilter::prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        declickSamples = std::max<std::int64_t> (1, voice::msToSamples (voice::kDeclickSeconds * 1000.0, sampleRate));
        rampSamples = static_cast<int> (declickSamples);
        reset();
    }

    void TrackFilter::reset() noexcept
    {
        current = {};
        cutoffRamp.reset (static_cast<float> (current.cutoffHz));
        resonanceRamp.reset (static_cast<float> (current.resonance));
        depthRamp.reset (static_cast<float> (current.envDepth));
        fade.reset (1.0f);
        modOctaves.reset (0.0f);
        modResonance.reset (0.0f);
        modDepth.reset (0.0f);
        modulated = false;
        fromWeights = toWeights = typeWeights (current.type);
        envelope.reset();
        leftState.reset();
        rightState.reset();
        coefficientsValid = false;
    }

    TrackFilter::Weights TrackFilter::typeWeights (FilterType type) noexcept
    {
        switch (type)
        {
            case FilterType::LowPass:  return { 0.0, 0.0, 1.0 };
            case FilterType::BandPass: return { 0.0, 1.0, 0.0 };
            case FilterType::HighPass: return { 1.0, -1.0, -1.0 };
            case FilterType::Notch:    return { 1.0, -1.0, 0.0 };
            case FilterType::Off:      break;
        }

        return { 1.0, 0.0, 0.0 };
    }

    TrackFilter::Weights TrackFilter::currentWeights() const noexcept
    {
        if (! fade.isRamping())
            return toWeights;

        const double t = fade.current();
        return { fromWeights[0] + (toWeights[0] - fromWeights[0]) * t,
                 fromWeights[1] + (toWeights[1] - fromWeights[1]) * t,
                 fromWeights[2] + (toWeights[2] - fromWeights[2]) * t };
    }

    void TrackFilter::set (const FilterSettings& settings, bool startEnvelope) noexcept
    {
        if (settings.type != current.type)
        {
            fromWeights = currentWeights();
            toWeights = typeWeights (settings.type);
            fade.reset (0.0f);
            fade.setTarget (1.0f, rampSamples);
        }

        current = settings;
        cutoffRamp.setTarget (static_cast<float> (settings.cutoffHz), rampSamples);
        resonanceRamp.setTarget (static_cast<float> (settings.resonance), rampSamples);
        depthRamp.setTarget (static_cast<float> (settings.envDepth), rampSamples);

        if (startEnvelope)
        {
            voice::AdsrEnvelope::Settings env;
            env.attackSamples = voice::msToSamples (settings.envAttackMs, sampleRate);
            env.decaySamples = voice::msToSamples (settings.envDecayMs, sampleRate);
            env.sustain = 0.0;
            env.releaseSamples = env.decaySamples;
            envelope.start (env, declickSamples);
        }
    }

    void TrackFilter::setModulation (double cutoffOctaves, double resonance, double envDepth, int modulationRamp) noexcept
    {
        modulated = true;
        modOctaves.setTarget (static_cast<float> (cutoffOctaves), modulationRamp);
        modResonance.setTarget (static_cast<float> (resonance), modulationRamp);
        modDepth.setTarget (static_cast<float> (envDepth), modulationRamp);
    }

    bool TrackFilter::isBypassed() const noexcept
    {
        return current.type == FilterType::Off && ! fade.isRamping();
    }

    void TrackFilter::updateCoefficients (double cutoff, double resonance, double modulation) noexcept
    {
        if (coefficientsValid && cutoff == lastCutoff && resonance == lastResonance && modulation == lastModulation)
            return;

        const double frequency = modulation != 0.0 ? cutoff * exp2Deterministic (modulation) : cutoff;
        coefficients.setCore (svfG (frequency, sampleRate), damping (resonance));
        lastCutoff = cutoff;
        lastResonance = resonance;
        lastModulation = modulation;
        coefficientsValid = true;
    }

    void TrackFilter::skipBypassed (int numSamples) noexcept
    {
        leftState.reset();
        rightState.reset();
        cutoffRamp.skip (numSamples);
        resonanceRamp.skip (numSamples);
        depthRamp.skip (numSamples);
        modOctaves.skip (numSamples);
        modResonance.skip (numSamples);
        modDepth.skip (numSamples);

        if (envelope.isActive())
            for (int i = 0; i < numSamples; ++i)
                envelope.next();
    }

    void TrackFilter::process (float* left, float* right, int numSamples) noexcept
    {
        for (int i = 0; i < numSamples; ++i)
        {
            // Fin d'un fondu vers Off, même au milieu d'un bloc : l'état repart de zéro au même
            // échantillon quelle que soit la taille des blocs.
            if (isBypassed())
            {
                skipBypassed (numSamples - i);
                return;
            }

            const double env = envelope.isActive() ? envelope.next() : 0.0;
            const double cutoff = cutoffRamp.next();
            double resonance = resonanceRamp.next();
            double depth = depthRamp.next();
            double lfoOctaves = 0.0;

            if (modulated) // LFO : sinon exactement les calculs d'avant le module 2.5
            {
                resonance += modResonance.next();
                depth += modDepth.next();
                lfoOctaves = modOctaves.next();
            }

            updateCoefficients (cutoff, resonance, modulated ? depth * env + lfoOctaves : depth * env);

            const Weights w = currentWeights();
            fade.next();
            const double wBand = w[1] * coefficients.k;

            double v1 = 0.0, v2 = 0.0;
            const double inL = left[i];
            leftState.tick (coefficients, inL, v1, v2);
            left[i] = static_cast<float> (w[0] * inL + wBand * v1 + w[2] * v2);

            const double inR = right[i];
            rightState.tick (coefficients, inR, v1, v2);
            right[i] = static_cast<float> (w[0] * inR + wBand * v1 + w[2] * v2);
        }
    }
}
