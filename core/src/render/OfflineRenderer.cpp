#include <decatrack/core/render/OfflineRenderer.h>

#include <algorithm>
#include <array>
#include <cmath>

namespace decatrack::render
{
    std::int64_t samplesForDuration (double seconds, double sampleRate) noexcept
    {
        if (! std::isfinite (seconds) || ! std::isfinite (sampleRate) || seconds <= 0.0 || sampleRate <= 0.0)
            return 0;

        return static_cast<std::int64_t> (std::llround (seconds * sampleRate));
    }

    bool OfflineRenderer::prepare (const RenderSettings& settings, RenderProcessor& processor)
    {
        target = nullptr;
        position = 0;
        blockCount = 0;

        blockSizes = settings.blockSizes.empty() ? std::vector<int> { settings.blockSize } : settings.blockSizes;

        const bool validBlocks = std::all_of (blockSizes.begin(), blockSizes.end(), [] (int n) { return n > 0; });

        if (! validBlocks || ! std::isfinite (settings.sampleRate) || settings.sampleRate <= 0.0
            || settings.numChannels <= 0)
        {
            buffer.setSize (0, 0);
            return false;
        }

        rate = settings.sampleRate;
        buffer.setSize (settings.numChannels, samplesForDuration (settings.seconds, settings.sampleRate));
        blockPointers.assign (static_cast<std::size_t> (settings.numChannels), nullptr);

        transport = Transport {};
        transport.prepare (rate);
        transport.setInternalTempo (settings.bpm);
        transport.setInternalPlaying (true);

        const int maxBlock = *std::max_element (blockSizes.begin(), blockSizes.end());
        inputBuffer = settings.input;
        inputScratch.assign (static_cast<std::size_t> (kNumInputChannels) * static_cast<std::size_t> (maxBlock), 0.0f);
        processor.prepare (rate, maxBlock, settings.numChannels);
        target = &processor;
        return true;
    }

    int OfflineRenderer::nextBlockLength() noexcept
    {
        const auto size = blockSizes[static_cast<std::size_t> (blockCount) % blockSizes.size()];
        return static_cast<int> (std::min<std::int64_t> (size, buffer.numFrames() - position));
    }

    bool OfflineRenderer::processNextBlock() noexcept
    {
        if (target == nullptr || position >= buffer.numFrames())
            return false;

        const int length = target->applyTempo (transport, nextBlockLength());

        for (int c = 0; c < buffer.numChannels(); ++c)
            blockPointers[static_cast<std::size_t> (c)] = buffer.channel (c) + position;

        const AudioBlockView view { blockPointers.data(), buffer.numChannels(), length };
        view.clear();

        transport.beginBlock (nullptr, length);

        if (inputBuffer != nullptr)
        {
            std::array<float*, kNumInputChannels> pointers {};
            const auto stride = inputScratch.size() / kNumInputChannels;

            for (int c = 0; c < kNumInputChannels; ++c)
            {
                float* const out = inputScratch.data() + static_cast<std::size_t> (c) * stride;
                pointers[static_cast<std::size_t> (c)] = out;

                for (int i = 0; i < length; ++i)
                {
                    const bool inside = c < inputBuffer->numChannels() && position + i < inputBuffer->numFrames();
                    out[i] = inside ? inputBuffer->channel (c)[position + i] : 0.0f;
                }
            }

            target->setInput ({ pointers.data(), kNumInputChannels, length });
        }

        target->process (transport, view);

        position += length;
        ++blockCount;
        return true;
    }

    bool OfflineRenderer::render (const RenderSettings& settings, RenderProcessor& processor)
    {
        if (! prepare (settings, processor))
            return false;

        while (processNextBlock())
        {
        }

        return true;
    }
}
