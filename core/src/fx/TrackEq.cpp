#include <decatrack/core/fx/TrackEq.h>
#include <decatrack/core/voice/VoiceMath.h>

#include <algorithm>

namespace decatrack::fx
{
    void TrackEq::prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        rampSamples = static_cast<int> (std::max<std::int64_t> (1, voice::msToSamples (voice::kDeclickSeconds * 1000.0, sampleRate)));
        reset();
    }

    void TrackEq::reset() noexcept
    {
        current = {};
        gainOffsets = {};
        modulated = false;

        for (int b = 0; b < kNumEqBands; ++b)
        {
            auto& band = bands[static_cast<std::size_t> (b)];
            band.frequency.reset (static_cast<float> (current.bands[static_cast<std::size_t> (b)].frequency));
            band.gain.reset (static_cast<float> (current.bands[static_cast<std::size_t> (b)].gainDb));
            band.left.reset();
            band.right.reset();
            band.coefficientsValid = false;
        }
    }

    void TrackEq::set (const EqSettings& settings) noexcept
    {
        for (int b = 0; b < kNumEqBands; ++b)
        {
            auto& band = bands[static_cast<std::size_t> (b)];
            const auto& target = settings.bands[static_cast<std::size_t> (b)];

            // Une bande à 0 dB qui ne tourne pas saute directement à sa nouvelle fréquence.
            if (band.isBypassed())
                band.frequency.reset (static_cast<float> (target.frequency));
            else
                band.frequency.setTarget (static_cast<float> (target.frequency), rampSamples);

            band.gain.setTarget (targetGain (b, target.gainDb), rampSamples);

            if (band.frequency.isRamping() || band.gain.isRamping())
                band.coefficientsValid = false;
        }

        current = settings;
    }

    float TrackEq::targetGain (int index, double gainDb) const noexcept
    {
        if (! modulated) // sans LFO : exactement le gain d'avant le module 2.5
            return static_cast<float> (gainDb);

        return static_cast<float> (std::clamp (gainDb + gainOffsets[static_cast<std::size_t> (index)], -kMaxEqGainDb, kMaxEqGainDb));
    }

    void TrackEq::setGainOffsets (const std::array<double, kNumEqBands>& offsetsDb) noexcept
    {
        modulated = true;
        gainOffsets = offsetsDb;

        for (int b = 0; b < kNumEqBands; ++b)
        {
            auto& band = bands[static_cast<std::size_t> (b)];
            const float target = targetGain (b, current.bands[static_cast<std::size_t> (b)].gainDb);

            if (target == band.gain.getTarget())
                continue;

            if (band.isBypassed())
                band.frequency.reset (static_cast<float> (current.bands[static_cast<std::size_t> (b)].frequency));

            // Pendant une rampe de set(), elle continue vers la nouvelle cible ; sinon palier.
            band.gain.setTarget (target, band.gain.isRamping() ? rampSamples : 0);
            band.coefficientsValid = false;
        }
    }

    bool TrackEq::isBypassed() const noexcept
    {
        return std::all_of (bands.begin(), bands.end(), [] (const Band& b) { return b.isBypassed(); });
    }

    void TrackEq::updateCoefficients (int index, Band& band, double frequency, double gainDb) noexcept
    {
        if (index == 0)
            band.coefficients = lowShelfCoefficients (frequency, gainDb, sampleRate);
        else if (index == 1)
            band.coefficients = bellCoefficients (frequency, gainDb, kMidQ, sampleRate);
        else
            band.coefficients = highShelfCoefficients (frequency, gainDb, sampleRate);
    }

    void TrackEq::process (float* left, float* right, int numSamples) noexcept
    {
        for (int b = 0; b < kNumEqBands; ++b)
        {
            auto& band = bands[static_cast<std::size_t> (b)];

            for (int i = 0; i < numSamples; ++i)
            {
                // Bande revenue à 0 dB, même au milieu d'un bloc : état remis à zéro au même
                // échantillon quelle que soit la taille des blocs.
                if (band.isBypassed())
                {
                    band.left.reset();
                    band.right.reset();
                    break;
                }

                const bool ramping = band.frequency.isRamping() || band.gain.isRamping();
                const double frequency = band.frequency.next();
                const double gain = band.gain.next();

                if (ramping || ! band.coefficientsValid)
                {
                    updateCoefficients (b, band, frequency, gain);
                    band.coefficientsValid = ! ramping;
                }

                left[i] = static_cast<float> (band.left.process (band.coefficients, left[i]));
                right[i] = static_cast<float> (band.right.process (band.coefficients, right[i]));
            }
        }
    }
}
