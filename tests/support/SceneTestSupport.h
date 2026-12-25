#pragma once

#include "VoiceTestSupport.h"

#include <catch2/catch_test_macros.hpp>

#include <decatrack/core/render/OfflineRenderer.h>
#include <decatrack/core/render/SamplerProcessor.h>

#include <memory>
#include <utility>
#include <vector>

namespace decatrack::test
{
    // Changement daté, appliqué avant le bloc qui commence à cet échantillon (ou après).
    using SceneMove = std::pair<std::int64_t, float>;          // position du crossfader
    using SceneEdit = std::pair<std::int64_t, model::Project>; // projet publié

    // Moteur piloté : déplace le crossfader, publie des projets et recueille le MIDI.
    class SceneDriver final : public render::RenderProcessor
    {
    public:
        SceneDriver (render::SamplerProcessor& wrapped, VoiceSampleFixture& samples,
                     rt::SnapshotExchange<model::Project>& exchange, std::vector<SceneMove> fader,
                     std::vector<SceneEdit> projectEdits, std::vector<seq::MidiEvent>* midiOut)
            : inner (wrapped), fixture (samples), projects (exchange), moves (std::move (fader)),
              edits (std::move (projectEdits)), midi (midiOut) {}

        void prepare (double rate, int maxBlock, int channels) override { inner.prepare (rate, maxBlock, channels); }

        void process (Transport& transport, const render::AudioBlockView& output) noexcept override
        {
            fixture.service();

            while (nextMove < moves.size() && moves[nextMove].first <= position)
                inner.setCrossfader (moves[nextMove++].second);

            while (nextEdit < edits.size() && edits[nextEdit].first <= position)
                projects.publish (std::make_unique<model::Project> (edits[nextEdit++].second));

            inner.process (transport, output);

            if (midi != nullptr)
                for (auto event : inner.midiOutput())
                {
                    event.offset += static_cast<int> (position);
                    midi->push_back (event);
                }

            position += output.numSamples;
        }

    private:
        render::SamplerProcessor& inner;
        VoiceSampleFixture& fixture;
        rt::SnapshotExchange<model::Project>& projects;
        std::vector<SceneMove> moves;
        std::vector<SceneEdit> edits;
        std::vector<seq::MidiEvent>* midi;
        std::size_t nextMove = 0, nextEdit = 0;
        std::int64_t position = 0;
    };

    // Rend le pattern (0, 0) à 48 kHz et 120 BPM avec les mouvements et les éditions donnés.
    inline render::MultiChannelBuffer renderScenes (const model::Project& project, VoiceSampleFixture& fixture,
                                                    std::vector<int> blockSizes, double seconds,
                                                    std::vector<SceneMove> moves = {}, std::vector<SceneEdit> edits = {},
                                                    std::vector<seq::MidiEvent>* midi = nullptr)
    {
        rt::SnapshotExchange<model::Project> projects;
        projects.publish (std::make_unique<model::Project> (project));

        render::SamplerProcessor sampler (projects, fixture.manager);
        SceneDriver driver (sampler, fixture, projects, std::move (moves), std::move (edits), midi);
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
