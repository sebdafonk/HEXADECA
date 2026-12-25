#include <decatrack/core/model/ProjectSerializer.h>
#include <decatrack/core/render/OfflineRenderer.h>
#include <decatrack/core/render/SamplerProcessor.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <functional>
#include <memory>
#include <vector>

using namespace decatrack;
using Catch::Approx;

namespace
{
    // Deux patterns d'un quart de mesure (4 pas), un trig au premier pas : A01 à 120 BPM (un pas =
    // 6000 échantillons à 48 kHz), A02 à 60 BPM.
    model::Project twoTempos()
    {
        model::Project project;
        project.patternTempo = true;

        for (int p = 0; p < 2; ++p)
        {
            auto& pattern = project.editPattern (0, p);
            pattern.setLength (4);
            pattern.step (0, 0).trig = model::TrigType::Sample;
            pattern.setTempo (p == 0 ? 120.0 : 60.0);
        }

        return project;
    }

    // Relève l'instant de chaque note on ; afterFirstBlock sert à changer de sélection en route.
    class NoteRecorder final : public render::RenderProcessor
    {
    public:
        explicit NoteRecorder (render::SamplerProcessor& wrapped) : inner (wrapped) {}

        void prepare (double rate, int maxBlock, int channels) override { inner.prepare (rate, maxBlock, channels); }
        int applyTempo (Transport& transport, int maxSamples) noexcept override { return inner.applyTempo (transport, maxSamples); }

        void process (Transport& transport, const render::AudioBlockView& output) noexcept override
        {
            inner.process (transport, output);

            for (const auto& event : inner.midiOutput())
                if ((event.status & 0xf0) == 0x90 && event.velocity > 0)
                    notes.push_back (position + event.offset);

            position += output.numSamples;

            if (afterFirstBlock)
                std::exchange (afterFirstBlock, nullptr)();
        }

        std::vector<long long> notes;
        std::function<void()> afterFirstBlock;

    private:
        render::SamplerProcessor& inner;
        long long position = 0;
    };

    std::vector<long long> noteTimes (const model::Project& project, int blockSize, double seconds,
                                      const model::Project* later = nullptr)
    {
        sample::SampleManagerConfig config;
        config.startThreads = false;
        sample::SampleManager manager (config);

        rt::SnapshotExchange<model::Project> projects;
        projects.publish (std::make_unique<model::Project> (project));

        render::SamplerProcessor sampler (projects, manager);
        NoteRecorder recorder (sampler);

        if (later != nullptr)
            recorder.afterFirstBlock = [&] { projects.publish (std::make_unique<model::Project> (*later)); };

        render::OfflineRenderer renderer;
        render::RenderSettings settings;
        settings.sampleRate = 48000.0;
        settings.seconds = seconds;
        settings.blockSize = blockSize;
        REQUIRE (renderer.render (settings, recorder));
        return recorder.notes;
    }
}

TEST_CASE ("Le tempo suit le pattern joue dans une chaine", "[tempo]")
{
    auto project = twoTempos();
    project.setSelection ({ 0, { 0, 1 } });

    // A01 : 24000 échantillons ; A02 : 48000.
    const std::vector<long long> expected { 0, 24000, 72000, 96000 };

    for (const int blockSize : { 1, 37, 512, 144000 })
    {
        INFO ("bloc " << blockSize);
        CHECK (noteTimes (project, blockSize, 3.0) == expected);
    }

    // Tempo du projet pour tous : un pattern toutes les 24000 à 120 BPM.
    project.patternTempo = false;
    CHECK (noteTimes (project, 512, 1.5) == std::vector<long long> { 0, 24000, 48000 });
}

TEST_CASE ("Le tempo change avec le pattern choisi, a la fin du pattern en cours", "[tempo]")
{
    const auto first = twoTempos();
    auto second = first;
    second.setSelection ({ 1, {} });

    CHECK (noteTimes (first, 512, 2.0, &second) == std::vector<long long> { 0, 24000, 72000 });
}

TEST_CASE ("Le tempo par pattern est enregistre avec le projet", "[tempo]")
{
    auto project = twoTempos();
    project.editPattern (0, 1).setTempo (87.5);
    CHECK (project.tempoOf (1) == Approx (87.5));
    CHECK (project.tempoOf (2) == Approx (project.tempo)); // pattern sans tempo propre

    const auto reloaded = model::loadProject (model::saveProject (project));
    REQUIRE (reloaded.ok());
    CHECK (reloaded.project == project);

    project.patternTempo = false;
    CHECK (project.tempoOf (1) == Approx (project.tempo));
}
