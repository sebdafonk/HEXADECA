#include <decatrack/core/live/LiveTrack.h>
#include <decatrack/core/voice/VoiceMath.h>

#include <algorithm>

namespace decatrack::live
{
    StereoLevels liveLevels (float volume, float pan) noexcept
    {
        const float level = std::clamp (volume, 0.0f, 1.0f) / model::paramInfo (model::ParamId::Volume).defaultValue;
        const float p = std::clamp (pan, -1.0f, 1.0f);
        return { p > 0.0f ? level * (1.0f - p) : level, p < 0.0f ? level * (1.0f + p) : level };
    }

    void selectInput (model::InputSource source, float a, float b, float& left, float& right) noexcept
    {
        source = model::pairForm (source); // a et b : la paire de la source (C D : les entrées C et D)

        if (source == model::InputSource::Sum)
        {
            left = right = a + b;
        }
        else if (source == model::InputSource::None)
        {
            left = right = 0.0f;
        }
        else
        {
            left = source == model::InputSource::B ? b : a;
            right = source == model::InputSource::A ? a : b;
        }
    }

    void LiveTrack::prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        declickSamples = std::max<std::int64_t> (1, voice::msToSamples (voice::kDeclickSeconds * 1000.0, sampleRate));
        step = 1.0 / static_cast<double> (declickSamples);
        current = next = LiveSource::None;
        selection = nextSelection = model::InputSource::Stereo;
        second = nextSecond = model::InputSource::None;
        firstUnit = secondUnit = 0.5f;
        snapInputs = true;
        inputGain.reset (1.0f);
        secondGain.reset (1.0f);
        wanted = false;
        continuous = true;
        gate = 0.0;
        envelope.reset();
        gateRemaining = -1;
        volume = model::paramInfo (model::ParamId::Volume).defaultValue;
        pan = modVolume = modPan = 0.0f;
        snapLevels = true;
        levelLeft.reset (1.0f);
        levelRight.reset (1.0f);
    }

    void LiveTrack::configure (LiveSource source, bool isContinuous, bool snap) noexcept
    {
        if (source != LiveSource::None)
        {
            if (! wanted)
                modVolume = modPan = 0.0f; // modulation d'avant : le moteur la redonne si elle existe

            next = source; // pris par settle(), porte fermée
        }
        else
        {
            next = current; // le signal en cours s'efface
        }

        wanted = source != LiveSource::None;
        continuous = isContinuous;

        if (snap)
        {
            current = next;
            gate = wanted && continuous ? 1.0 : 0.0;
            snapLevels = true;
        }
    }

    void LiveTrack::setSelection (model::InputSource input) noexcept
    {
        nextSelection = input;

        if (snapLevels) // premier bloc : sans fondu
            selection = input;
    }

    void LiveTrack::setInputMix (float unitGain, model::InputSource secondInput, float secondUnitGain) noexcept
    {
        nextSecond = secondInput;
        firstUnit = unitGain;
        secondUnit = secondUnitGain;
        const auto ramp = static_cast<int> (declickSamples);

        if (snapInputs) // premier bloc : sans rampe
        {
            second = secondInput;
            inputGain.reset (model::inputGainFromUnit (unitGain));
            secondGain.reset (model::inputGainFromUnit (secondUnitGain));
            snapInputs = false;
            return;
        }

        inputGain.setTarget (model::inputGainFromUnit (unitGain), ramp);
        secondGain.setTarget (model::inputGainFromUnit (secondUnitGain), ramp);
    }

    void LiveTrack::settle() noexcept
    {
        if (gate == 0.0)
        {
            current = next;
            selection = nextSelection;
            second = nextSecond;
        }
    }

    void LiveTrack::retarget (int rampSamples) noexcept
    {
        const auto target = liveLevels (volume + modVolume, pan + modPan);

        if (snapLevels)
        {
            levelLeft.reset (target.left);
            levelRight.reset (target.right);
            snapLevels = false;
            return;
        }

        levelLeft.setTarget (target.left, rampSamples);
        levelRight.setTarget (target.right, rampSamples);
    }

    void LiveTrack::setLevels (float newVolume, float newPan) noexcept
    {
        volume = newVolume;
        pan = newPan;
        retarget (static_cast<int> (declickSamples));
    }

    void LiveTrack::setModulation (float volumeOffset, float panOffset, int rampSamples) noexcept
    {
        modVolume = volumeOffset;
        modPan = panOffset;
        retarget (rampSamples);
    }

    void LiveTrack::trigger (const voice::AdsrEnvelope::Settings& settings, std::int64_t gateSamples) noexcept
    {
        envelope.start (settings, declickSamples);
        gateRemaining = gateSamples;
    }

    void LiveTrack::release() noexcept
    {
        envelope.noteOff();
        gateRemaining = -1;
    }

    namespace
    {
        // Les deux échantillons de la paire de la source (nullptr : silence).
        void readInput (model::InputSource source, const float* const* pairs, int i, float& left, float& right) noexcept
        {
            const auto* a = pairs[model::inputPair (source) * 2];
            const auto* b = pairs[model::inputPair (source) * 2 + 1];

            if (a == nullptr || b == nullptr)
                left = right = 0.0f;
            else
                selectInput (source, a[i], b[i], left, right);
        }
    }

    int LiveTrack::process (const float* inA, const float* inB, const float* inC, const float* inD,
                            float* left, float* right, int numSamples) noexcept
    {
        const bool isInput = current == LiveSource::Input;
        const auto select = isInput ? selection : model::InputSource::Stereo;
        const bool hasSecond = isInput && second != model::InputSource::None;
        const float* const pairs[4] = { inA, inB, inC, inD };

        for (int i = 0; i < numSamples; ++i)
        {
            const bool swapping = changing();

            if (swapping && gate == 0.0)
                return i; // settle() avant la suite

            if (gateRemaining == 0)
                envelope.noteOff();

            if (gateRemaining >= 0)
                --gateRemaining;

            const double env = envelope.isActive() ? envelope.next() : 0.0;
            const double target = ! wanted || swapping ? 0.0 : (continuous ? 1.0 : env);

            if (gate < target)
                gate = target - gate <= step ? target : gate + step;
            else if (gate > target)
                gate = gate - target <= step ? target : gate - step;

            const float levelL = levelLeft.next();
            const float levelR = levelRight.next();
            const float gain = isInput ? inputGain.next() : 1.0f;
            const float gain2 = hasSecond ? secondGain.next() : 1.0f;

            if (gate == 0.0)
                continue;

            float l = 0.0f, r = 0.0f;

            if (isInput)
            {
                readInput (select, pairs, i, l, r);
                l *= gain;
                r *= gain;

                if (hasSecond)
                {
                    float l2 = 0.0f, r2 = 0.0f;
                    readInput (second, pairs, i, l2, r2);
                    l += l2 * gain2;
                    r += r2 * gain2;
                }
            }
            else
            {
                if (inA == nullptr || inB == nullptr)
                    continue;

                selectInput (select, inA[i], inB[i], l, r);
            }

            const auto g = static_cast<float> (gate);
            left[i] += l * levelL * g;
            right[i] += r * levelR * g;
        }

        return numSamples;
    }
}
