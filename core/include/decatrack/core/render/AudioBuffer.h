#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace decatrack::render
{
    // Vue non propriétaire sur un bloc audio planaire : numChannels pointeurs vers numSamples
    // échantillons. C'est ce que reçoit le traitement audio : pas d'allocation, pas de copie.
    // Un pointeur de canal peut être nul (bus désactivé par l'hôte) : le traitement l'ignore.
    struct AudioBlockView
    {
        float* const* channels = nullptr;
        int numChannels = 0;
        int numSamples = 0;

        float* channel (int index) const noexcept { return channels[index]; }

        void clear() const noexcept
        {
            for (int c = 0; c < numChannels; ++c)
                if (channels[c] != nullptr)
                    for (int i = 0; i < numSamples; ++i)
                        channels[c][i] = 0.0f;
        }
    };

    // Tampon multicanal planaire, propriétaire de ses données (alloué hors du thread audio).
    // Les canaux sont contigus : canal c = data[c * numFrames .. (c + 1) * numFrames).
    class MultiChannelBuffer
    {
    public:
        MultiChannelBuffer() = default;
        MultiChannelBuffer (int numChannels, std::int64_t numFrames) { setSize (numChannels, numFrames); }

        // Alloue et remet à zéro.
        void setSize (int numChannels, std::int64_t numFrames)
        {
            channelCount = numChannels > 0 ? numChannels : 0;
            frameCount = numFrames > 0 ? numFrames : 0;
            samples.assign (static_cast<std::size_t> (channelCount) * static_cast<std::size_t> (frameCount), 0.0f);
        }

        int numChannels() const noexcept { return channelCount; }
        std::int64_t numFrames() const noexcept { return frameCount; }

        float* channel (int index) noexcept { return samples.data() + offsetOf (index); }
        const float* channel (int index) const noexcept { return samples.data() + offsetOf (index); }

        float sample (int channelIndex, std::int64_t frame) const noexcept { return channel (channelIndex)[frame]; }

        bool operator== (const MultiChannelBuffer&) const = default;

    private:
        std::size_t offsetOf (int index) const noexcept
        {
            return static_cast<std::size_t> (index) * static_cast<std::size_t> (frameCount);
        }

        int channelCount = 0;
        std::int64_t frameCount = 0;
        std::vector<float> samples;
    };
}
