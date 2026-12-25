#pragma once

#include "VoiceTestSupport.h"

#include <catch2/catch_test_macros.hpp>

#include <decatrack/core/render/OfflineRenderer.h>
#include <decatrack/core/render/SamplerProcessor.h>

#include <memory>
#include <utility>
#include <vector>

// Moteur piloté pour les machines sans sample (module 2.10) : entrée audio, touches de looper,
// projets publiés en route. Un événement prend effet au premier bloc qui commence à son
// échantillon ou après.
namespace decatrack::test
{
    struct LooperPress
    {
        std::int64_t at = 0;
        live::LooperCommand command = live::LooperCommand::Record;
        int track = 0;
    };

    struct RecorderPress
    {
        std::int64_t at = 0;
        live::RecorderCommand command = live::RecorderCommand::Record;
        int track = 0;
    };

    struct LiveScript
    {
        render::MultiChannelBuffer input;                                  // entrées A et B
        std::vector<LooperPress> presses;                                  // dans l'ordre
        std::vector<std::pair<std::int64_t, model::Project>> edits;        // dans l'ordre
        std::vector<std::pair<std::int64_t, float>> fader;                 // crossfader
        std::vector<RecorderPress> records;                                // touches REC (module 2.9)
        double maxLoopSeconds = live::kMaxLoopSeconds;
        double bpm = 120.0;
    };

    class LiveDriver final : public render::RenderProcessor
    {
    public:
        LiveDriver (render::SamplerProcessor& wrapped, VoiceSampleFixture& samples,
                    rt::SnapshotExchange<model::Project>& exchange, const LiveScript& events)
            : inner (wrapped), fixture (samples), projects (exchange), script (events) {}

        void prepare (double rate, int maxBlock, int channels) override { inner.prepare (rate, maxBlock, channels); }

        void setInput (const render::AudioBlockView& input) noexcept override { inner.setInput (input); }

        void process (Transport& transport, const render::AudioBlockView& output) noexcept override
        {
            fixture.service();

            while (nextEdit < script.edits.size() && script.edits[nextEdit].first <= position)
            {
                inner.reserveLoopers (script.edits[nextEdit].second);
                projects.publish (std::make_unique<model::Project> (script.edits[nextEdit++].second));
            }

            while (nextPress < script.presses.size() && script.presses[nextPress].at <= position)
            {
                const auto& press = script.presses[nextPress++];
                inner.looperCommand (press.track, press.command);
            }

            while (nextRecord < script.records.size() && script.records[nextRecord].at <= position)
            {
                const auto& press = script.records[nextRecord++];
                inner.reserveRecorders (std::uint32_t { 1 } << press.track); // comme l'interface
                inner.recorderCommand (press.track, press.command);
            }

            while (nextMove < script.fader.size() && script.fader[nextMove].first <= position)
                inner.setCrossfader (script.fader[nextMove++].second);

            inner.process (transport, output);
            position += output.numSamples;
        }

    private:
        render::SamplerProcessor& inner;
        VoiceSampleFixture& fixture;
        rt::SnapshotExchange<model::Project>& projects;
        const LiveScript& script;
        std::size_t nextEdit = 0, nextPress = 0, nextMove = 0, nextRecord = 0;
        std::int64_t position = 0;
    };

    // Entrée de bruit déterministe, différente sur A et sur B.
    inline render::MultiChannelBuffer makeInputNoise (std::int64_t frames, std::uint32_t seed = 210u)
    {
        render::MultiChannelBuffer buffer (kNumInputChannels, frames);

        for (int c = 0; c < kNumInputChannels; ++c)
            for (std::int64_t k = 0; k < frames; ++k)
            {
                seed = seed * 1664525u + 1013904223u;
                buffer.channel (c)[k] = static_cast<float> (static_cast<double> (seed >> 8) / 16777216.0 - 0.5);
            }

        return buffer;
    }

    // Rend le pattern (0, 0) à 48 kHz (un pas = 6000 échantillons à 120 BPM).
    inline render::MultiChannelBuffer renderLive (const model::Project& project, VoiceSampleFixture& fixture,
                                                  const LiveScript& script, std::vector<int> blockSizes, double seconds)
    {
        rt::SnapshotExchange<model::Project> projects;
        projects.publish (std::make_unique<model::Project> (project));

        render::SamplerProcessor sampler (projects, fixture.manager);
        sampler.setMaxLoopSeconds (script.maxLoopSeconds);
        sampler.reserveLoopers (project);
        LiveDriver driver (sampler, fixture, projects, script);
        render::OfflineRenderer renderer;

        render::RenderSettings settings;
        settings.sampleRate = 48000.0;
        settings.seconds = seconds;
        settings.blockSizes = std::move (blockSizes);
        settings.bpm = script.bpm;
        settings.input = &script.input;

        REQUIRE (renderer.render (settings, driver));
        return renderer.output();
    }
}
