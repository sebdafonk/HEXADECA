#include "SampleRendering.h"

#include <decatrack/core/Constants.h>
#include <decatrack/core/render/DemoKit.h>
#include <decatrack/core/render/SamplerProcessor.h>
#include <decatrack/core/sample/SampleManager.h>
#include <decatrack/core/session/PatternEditing.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>

namespace decatrack::tools
{
    namespace
    {
        // Banc seulement : le thread de streaming est remplacé par un appel avant chaque bloc, ce qui
        // rend la lecture Static déterministe (aucune course avec le disque). Compte aussi le MIDI.
        class ManualStreamingProcessor final : public render::RenderProcessor
        {
        public:
            ManualStreamingProcessor (render::SamplerProcessor& wrapped, sample::SampleManager& manager)
                : inner (wrapped), samples (manager) {}

            void prepare (double rate, int maxBlock, int channels) override { inner.prepare (rate, maxBlock, channels); }

            void process (Transport& transport, const render::AudioBlockView& output) noexcept override
            {
                samples.serviceStreams();
                inner.process (transport, output);
                midiEvents += inner.midiOutput().size();
            }

            int applyTempo (Transport& transport, int maxSamples) noexcept override
            {
                return inner.applyTempo (transport, maxSamples);
            }

            std::size_t midiEvents = 0;

        private:
            render::SamplerProcessor& inner;
            sample::SampleManager& samples;
        };

        // Charge les samples (slots 0, 1...) et les donne aux pistes de la part jouée : piste t =
        // sample t modulo leur nombre, machine Flex ou Static.
        bool assignSamples (const Options& options, const std::vector<std::filesystem::path>& files,
                            model::Project& project, sample::SampleManager& manager)
        {
            const auto kind = options.staticMachine ? sample::SlotKind::Static : sample::SlotKind::Flex;
            const int count = static_cast<int> (files.size());

            if (count > std::min (kNumFlexSlots, kNumStaticSlots))
            {
                std::fprintf (stderr, "Trop de samples.\n");
                return false;
            }

            for (int i = 0; i < count; ++i)
            {
                const auto& file = files[static_cast<std::size_t> (i)];

                if (options.staticMachine)
                    manager.loadStatic (i, file);
                else
                    manager.loadFlex (i, file);
            }

            manager.waitUntilIdle();

            for (int i = 0; i < count; ++i)
            {
                const auto status = manager.status (kind, i);

                if (status.state != sample::SlotState::Ready)
                {
                    std::fprintf (stderr, "Sample refuse : %s (%s)\n", files[static_cast<std::size_t> (i)].string().c_str(),
                                  status.error.c_str());
                    return false;
                }

                std::printf ("Sample %d : %s, %d canal(aux), %.0f Hz, %lld trames\n", i + 1, status.file.string().c_str(),
                             status.numChannels, status.sampleRate, static_cast<long long> (status.numFrames));
            }

            const int bank = options.bank - 1;
            auto& part = project.editPart (bank, project.pattern (bank, options.pattern - 1).partIndex);

            for (int t = 0; t < kNumTracks; ++t)
            {
                auto& sound = part.track (t);
                sound.machine = options.staticMachine ? model::MachineType::Static : model::MachineType::Flex;
                sound.sampleSlot = t % count;
            }

            return true;
        }

        // --project sans --sample : les samples du projet, chacun dans son slot ; les pistes gardent leurs
        // machines et leurs slots. Un fichier introuvable laisse son slot vide.
        void loadProjectSamples (const model::Project& project, sample::SampleManager& manager)
        {
            int loaded = 0, missing = 0;

            const auto load = [&] (const std::string& stored, int slot, bool isStatic)
            {
                if (stored.empty())
                    return;

                const auto file = session::pathFromUtf8 (stored);
                std::error_code error;

                if (! std::filesystem::is_regular_file (file, error))
                {
                    ++missing;
                    return;
                }

                if (isStatic)
                    manager.loadStatic (slot, file);
                else
                    manager.loadFlex (slot, file);

                ++loaded;
            };

            for (int i = 0; i < kNumFlexSlots; ++i)
                load (project.samples->flex[static_cast<std::size_t> (i)], i, false);

            for (int i = 0; i < kNumStaticSlots; ++i)
                load (project.samples->statics[static_cast<std::size_t> (i)], i, true);

            manager.waitUntilIdle();
            std::printf ("Samples du projet : %d charges, %d introuvables\n", loaded, missing);
        }
    }

    void printPeaks (mix::MixerMeters& meters)
    {
        const auto dbfs = [] (float peak) { return peak > 0.0f ? 20.0 * std::log10 (static_cast<double> (peak)) : -999.0; };

        std::printf ("Cretes (dBFS, apres fader) :");

        for (int m = 0; m < mix::MixerMeters::kNumMeters; ++m)
        {
            const auto peak = meters.takePeak (m);
            const float loudest = std::max (peak.left, peak.right);

            if (m == mix::MixerMeters::kMainMeter)
                std::printf ("\n  Mix %.1f%s\n", dbfs (loudest), meters.clipped (m) ? " (DEPASSE 0 dBFS)" : "");
            else if (loudest > 0.0f)
                std::printf (" T%d %.1f", m + 1, dbfs (loudest));
        }
    }

    bool renderSamples (const Options& options, model::Project& project,
                        const render::RenderSettings& settings, render::OfflineRenderer& renderer, int& notes,
                        std::size_t& midiEvents)
    {
        sample::SampleManagerConfig config;
        config.startThreads = false;
        sample::SampleManager manager (config);

        auto files = options.samples;
        const bool ownSamples = files.empty() && ! options.projectFile.empty();

        if (ownSamples)
            loadProjectSamples (project, manager);

        if (files.empty() && ! ownSamples)
        {
            files = render::writeDemoKit (std::filesystem::temp_directory_path() / "decatrack-demo-kit");
            std::printf ("Kit de demo synthetique : %zu sons\n", files.size());

            if (files.empty())
            {
                std::fprintf (stderr, "Echec d'ecriture du kit de demo.\n");
                return false;
            }
        }

        if (! ownSamples && ! assignSamples (options, files, project, manager))
            return false;

        rt::SnapshotExchange<model::Project> projects;
        projects.publish (std::make_unique<model::Project> (project));

        render::SamplerProcessor processor (projects, manager);
        processor.setActiveTrackOutputs (options.hostOutputs);
        ManualStreamingProcessor driver (processor, manager);

        if (! renderer.render (settings, driver))
        {
            std::fprintf (stderr, "Rendu impossible avec ces reglages.\n");
            return false;
        }

        printPeaks (processor.meters());
        notes = processor.notesStarted();
        midiEvents = driver.midiEvents;
        std::uint64_t underruns = 0;

        for (int i = 0; i < manager.numStreams(); ++i)
            underruns += manager.stream (i).underrunFrames();

        if (underruns > 0)
            std::printf ("Static : %llu trames de silence (lecture disque en retard)\n",
                         static_cast<unsigned long long> (underruns));

        return true;
    }
}
