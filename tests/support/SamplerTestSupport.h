#pragma once

#include "VoiceTestSupport.h"

#include <catch2/catch_test_macros.hpp>

#include <decatrack/core/render/OfflineRenderer.h>
#include <decatrack/core/render/SamplerProcessor.h>

#include <functional>
#include <memory>
#include <utility>
#include <vector>

namespace decatrack::test
{
    // Le thread de streaming est remplacé par un service avant chaque bloc (rendu déterministe).
    // afterBlock (facultatif) : appelé après chaque bloc, avec l'échantillon de début du bloc.
    class ServicedProcessor final : public render::RenderProcessor
    {
    public:
        using BlockCallback = std::function<void (const render::SamplerProcessor&, std::int64_t)>;

        ServicedProcessor (render::SamplerProcessor& wrapped, VoiceSampleFixture& samples, BlockCallback callback = {})
            : inner (wrapped), fixture (samples), afterBlock (std::move (callback)) {}

        void prepare (double rate, int maxBlock, int channels) override { inner.prepare (rate, maxBlock, channels); }

        void process (Transport& transport, const render::AudioBlockView& output) noexcept override
        {
            fixture.service();
            inner.process (transport, output);

            if (afterBlock)
                afterBlock (inner, position);

            position += output.numSamples;
        }

    private:
        render::SamplerProcessor& inner;
        VoiceSampleFixture& fixture;
        BlockCallback afterBlock;
        std::int64_t position = 0;
    };

    // Rend le pattern (0, 0) du projet par le moteur complet : 48 kHz, 120 BPM (un pas = 6000
    // échantillons), horloge interne.
    inline render::MultiChannelBuffer renderSamplerProject (const model::Project& project, VoiceSampleFixture& fixture,
                                                            std::vector<int> blockSizes = { 512 }, double seconds = 2.0,
                                                            ServicedProcessor::BlockCallback afterBlock = {})
    {
        rt::SnapshotExchange<model::Project> projects;
        projects.publish (std::make_unique<model::Project> (project));

        render::SamplerProcessor sampler (projects, fixture.manager);
        ServicedProcessor driver (sampler, fixture, std::move (afterBlock));
        render::OfflineRenderer renderer;

        render::RenderSettings settings;
        settings.sampleRate = 48000.0;
        settings.seconds = seconds;
        settings.blockSizes = std::move (blockSizes);
        settings.bpm = 120.0;

        REQUIRE (renderer.render (settings, driver));
        return renderer.output();
    }
}
