#include <decatrack/core/render/SamplerProcessor.h>

#include <algorithm>

// Entrées du moteur (2026-12-19) : le volume de chaque paire (A B, C D) s'applique avant les machines,
// les recorders et l'écoute directe ; l'écoute directe ajoute l'entrée au mix principal, avant la piste
// master et le niveau du master.
namespace decatrack::render
{
    void SamplerProcessor::setInput (const AudioBlockView& input) noexcept
    {
        // 2 canaux : A B seulement ; 4 canaux : A B, puis C D.
        const bool ab = input.numChannels >= kChannelsPerBus;
        const bool cd = input.numChannels >= kNumInputChannels;
        pendingInput = { ab ? input.channel (0) : nullptr, ab ? input.channel (1) : nullptr,
                         cd ? input.channel (2) : nullptr, cd ? input.channel (3) : nullptr };
        pendingInputSamples = input.numSamples;
    }

    void SamplerProcessor::prepareInput() noexcept
    {
        inputScaled.assign (static_cast<std::size_t> (kNumInputChannels) * static_cast<std::size_t> (scratchFrames), 0.0f);
        pendingInput.fill (nullptr);
        pendingInputSamples = 0;

        for (auto& ramp : directRamps)
            ramp.reset (0.0f);
    }

    void SamplerProcessor::applyInput (const AudioBlockView& output) noexcept
    {
        const int n = pendingInputSamples;
        auto in = pendingInput;
        const auto rampSamples = static_cast<int> (sampleRate * 0.02);

        for (int pair = 0; pair < kNumInputPairs; ++pair)
        {
            const auto left = static_cast<std::size_t> (pair * kChannelsPerBus);
            const float gain = model::inputGainFromUnit (project->inputGain[static_cast<std::size_t> (pair)]);

            if (gain != 1.0f && in[left] != nullptr && in[left + 1] != nullptr && n <= scratchFrames)
            {
                for (std::size_t side = 0; side < 2; ++side)
                {
                    float* const scaled = inputScaled.data() + (left + side) * static_cast<std::size_t> (scratchFrames);

                    for (int i = 0; i < n; ++i)
                        scaled[i] = in[left + side][i] * gain;

                    in[left + side] = scaled;
                }
            }
        }

        rack.setInput (in[0], in[1], in[2], in[3], n);
        pendingInput.fill (nullptr);

        const bool hasMain = output.numChannels >= kChannelsPerBus;

        for (int pair = 0; pair < kNumInputPairs; ++pair)
        {
            const auto left = static_cast<std::size_t> (pair * kChannelsPerBus);
            const float amount = project->inputDirect[static_cast<std::size_t> (pair)];
            auto& ramp = directRamps[static_cast<std::size_t> (pair)];
            ramp.setTarget (amount * amount, rampSamples);
            const bool present = hasMain && in[left] != nullptr && in[left + 1] != nullptr && n <= output.numSamples;

            if (! present || (ramp.getTarget() == 0.0f && ! ramp.isRamping()))
            {
                ramp.skip (output.numSamples);
                continue;
            }

            float* const mainLeft = output.channel (0);
            float* const mainRight = output.channel (1);

            for (int i = 0; i < n; ++i)
            {
                const float g = ramp.next();
                mainLeft[i] += in[left][i] * g;
                mainRight[i] += in[left + 1][i] * g;
            }
        }
    }
}
