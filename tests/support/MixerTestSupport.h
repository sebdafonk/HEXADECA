#pragma once

#include <decatrack/core/Constants.h>
#include <decatrack/core/mix/Mixer.h>
#include <decatrack/core/model/Project.h>
#include <decatrack/core/render/AudioBuffer.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

namespace decatrack::test
{
    // Signal d'entrée exact d'une piste, fonction de l'échantillon absolu : dents de scie de période
    // différente par piste, droite opposée à gauche (valeurs exactes en float).
    inline float mixInputLeft (int track, std::int64_t k)
    {
        const auto period = static_cast<std::int64_t> (40 + 7 * track);
        return static_cast<float> (k % period) / static_cast<float> (period) - 0.5f;
    }

    inline float mixInputRight (int track, std::int64_t k) { return -0.5f * mixInputLeft (track, k); }

    // Un changement de réglages : le projet s'applique à partir de l'échantillon at (début de bloc).
    struct MixChange
    {
        std::int64_t at = 0;
        model::Project project;
    };

    struct MixRunSettings
    {
        std::int64_t frames = 4800;
        std::vector<int> blockSizes { 512 };
        std::uint32_t activeTrackOutputs = 0;
        int numChannels = kNumOutputChannels;
        double sampleRate = 48000.0;

        // Piste qui sonne à l'échantillon k (sinon : skipTrack). Par défaut : toutes, tout le temps.
        std::function<bool (int track, std::int64_t k)> sounding;
    };

    // Pilote le mixeur seul comme SamplerProcessor : par bloc, beginBlock, puis morceaux de 64
    // échantillons au plus (une piste sonne ou non sur tout le morceau ; sounding est lu au début
    // du morceau, et ses changements doivent tomber sur des multiples de 64), puis endBlock. Les blocs
    // sont coupés aux changements de réglages, pour que ceux-ci tombent au même échantillon quelle
    // que soit la taille de bloc.
    inline render::MultiChannelBuffer runMixer (mix::Mixer& mixer, const std::vector<MixChange>& changes,
                                                const MixRunSettings& settings)
    {
        render::MultiChannelBuffer out (settings.numChannels, settings.frames);
        mixer.prepare (settings.sampleRate);

        std::vector<float*> pointers (static_cast<std::size_t> (settings.numChannels));
        std::array<float, 64> left {}, right {};
        std::int64_t position = 0;
        std::size_t blockIndex = 0;

        while (position < settings.frames)
        {
            std::int64_t size = settings.blockSizes[blockIndex++ % settings.blockSizes.size()];
            const model::Project* project = nullptr;

            for (const auto& change : changes)
            {
                if (change.at <= position)
                    project = &change.project;
                else
                    size = std::min (size, change.at - position);
            }

            size = std::min (size, settings.frames - position);

            for (int c = 0; c < settings.numChannels; ++c)
                pointers[static_cast<std::size_t> (c)] = out.channel (c) + position;

            const render::AudioBlockView view { pointers.data(), settings.numChannels, static_cast<int> (size) };
            mixer.beginBlock (*project, settings.activeTrackOutputs);

            for (int start = 0; start < size;)
            {
                // Morceaux calés sur les multiples absolus de 64 : « sounding » change au même
                // échantillon quelle que soit la taille de bloc.
                const auto toBoundary = 64 - (position + start) % 64;
                const int n = static_cast<int> (std::min<std::int64_t> (toBoundary, size - start));

                for (int t = 0; t < kNumTracks; ++t)
                {
                    const auto first = position + start;

                    if (settings.sounding && ! settings.sounding (t, first))
                    {
                        mixer.skipTrack (t, n);
                        continue;
                    }

                    for (int i = 0; i < n; ++i)
                    {
                        left[static_cast<std::size_t> (i)] = mixInputLeft (t, first + i);
                        right[static_cast<std::size_t> (i)] = mixInputRight (t, first + i);
                    }

                    mixer.addTrack (t, left.data(), right.data(), n, view, start);
                }

                start += n;
            }

            mixer.endBlock (view);
            position += size;
        }

        return out;
    }

    inline int leftChannelOf (int track) { return trackOutputBus (track) * kChannelsPerBus; }
    inline int rightChannelOf (int track) { return leftChannelOf (track) + 1; }
}
