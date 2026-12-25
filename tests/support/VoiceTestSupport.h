#pragma once

#include "AudioFileBuilder.h"

#include <decatrack/core/render/WavFile.h>
#include <decatrack/core/sample/SampleManager.h>
#include <decatrack/core/voice/SampleVoice.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

namespace decatrack::test
{
    // Rampe exacte : trame k = k / 65536 (canal 0), -k / 65536 (canal 1). Hermite reproduit une
    // droite : la sortie d'une voix donne directement sa position de lecture.
    inline render::MultiChannelBuffer makeRamp (int numChannels, std::int64_t numFrames)
    {
        render::MultiChannelBuffer buffer (numChannels, numFrames);

        for (int c = 0; c < numChannels; ++c)
            for (std::int64_t k = 0; k < numFrames; ++k)
                buffer.channel (c)[k] = static_cast<float> ((c == 0 ? 1.0 : -1.0) * static_cast<double> (k) / 65536.0);

        return buffer;
    }

    inline render::MultiChannelBuffer makeConstant (int numChannels, std::int64_t numFrames, float value)
    {
        render::MultiChannelBuffer buffer (numChannels, numFrames);

        for (int c = 0; c < numChannels; ++c)
            std::fill (buffer.channel (c), buffer.channel (c) + numFrames, value);

        return buffer;
    }

    // Un sample écrit en WAV float 32 (exact), chargé dans le slot Flex 0 et le slot Static 0 d'un
    // gestionnaire manuel. service() joue le rôle du thread de streaming entre deux blocs.
    struct VoiceSampleFixture
    {
        VoiceSampleFixture (const std::string& name, const render::MultiChannelBuffer& audio, int fileRate,
                            std::int64_t preloadFrames = 32768)
            : dir (name), manager (makeConfig (preloadFrames))
        {
            const auto bytes = render::encodeWav (audio, 0, audio.numChannels(), fileRate, render::WavSampleFormat::Float32);
            const auto file = dir.write ("sample.wav", bytes);
            manager.loadFlex (0, file);
            manager.loadStatic (0, file);
            manager.waitUntilIdle();
            slots = manager.acquireSlots();
        }

        static sample::SampleManagerConfig makeConfig (std::int64_t preloadFrames)
        {
            sample::SampleManagerConfig config;
            config.cache = std::make_shared<sample::SampleCache>();
            config.startThreads = false;
            config.staticPreloadFrames = preloadFrames;
            return config;
        }

        void service() { manager.serviceStreams(); }

        std::uint64_t underruns()
        {
            std::uint64_t total = 0;

            for (int i = 0; i < manager.numStreams(); ++i)
                total += manager.stream (i).underrunFrames();

            return total;
        }

        TempDir dir;
        sample::SampleManager manager;
        const sample::SampleSlotTable* slots = nullptr;
    };

    struct StereoOut
    {
        std::vector<float> left;
        std::vector<float> right;
    };

    // Rend une voix par blocs de blockSize, avec service() du flux Static entre deux blocs.
    inline StereoOut renderVoice (VoiceSampleFixture& fixture, voice::SampleVoice& voice, int total, int blockSize)
    {
        StereoOut out { std::vector<float> (static_cast<std::size_t> (total), 0.0f),
                        std::vector<float> (static_cast<std::size_t> (total), 0.0f) };

        for (int done = 0; done < total;)
        {
            const int n = std::min (blockSize, total - done);
            voice.render (*fixture.slots, out.left.data() + done, out.right.data() + done, n);
            fixture.service();
            done += n;
        }

        return out;
    }
}
