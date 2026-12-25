// decatrack_render : banc de test hors ligne. Rend un pattern d'un projet DecaTrack en WAV
// (un fichier par bus, ou un seul fichier multicanal) et affiche l'empreinte du rendu.
// Par défaut, les trigs jouent le kit de démo synthétique avec les voix et le mixeur ; --sample
// remplace le kit par des fichiers ; --test-tones reprend le générateur de test du module 0.4.

#include "RenderOptions.h"
#include "SampleRendering.h"

#include <decatrack/core/Constants.h>
#include <decatrack/core/model/ProjectSerializer.h>
#include <decatrack/core/render/DemoKit.h>
#include <decatrack/core/model/ProjectFile.h>
#include <decatrack/core/render/DemoProject.h>
#include <decatrack/core/render/OfflineRenderer.h>
#include <decatrack/core/render/RenderCompare.h>
#include <decatrack/core/render/RenderFiles.h>
#include <decatrack/core/render/TestToneGenerator.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace
{
    using namespace decatrack;
    using tools::Options;

    std::optional<model::Project> loadProjectFile (const std::filesystem::path& file)
    {
        const auto bytes = render::readBinaryFile (file);
        auto result = model::decodeProject (bytes, file.parent_path()); // chemins relatifs compris

        if (! result.ok())
        {
            std::fprintf (stderr, "Projet illisible : %s\n", file.string().c_str());
            return std::nullopt;
        }

        return std::move (result.project);
    }

    // --swing, --scale, --track-length : appliqués au pattern joué.
    void applyPatternOptions (const Options& options, model::Project& project)
    {
        if (! options.swing && ! options.scale && options.trackLengths.empty())
            return;

        auto& pattern = project.editPattern (options.bank - 1, options.pattern - 1);

        if (options.swing)
            pattern.setSwing (*options.swing);

        if (options.scale)
            pattern.setScale (*options.scale);

        for (const auto& [track, steps] : options.trackLengths)
            pattern.setTrackLength (track - 1, steps);
    }

    // --master, --level, --balance, --mute, --solo, --route, --pre-fader, --mix-demo.
    bool applyMixOptions (const Options& options, model::Project& project)
    {
        if (options.mixDemo)
            render::applyDemoMix (project);

        if (options.masterDb)
            project.setMasterLevel (*options.masterDb);

        if (options.cueDb)
            project.setCueLevel (*options.cueDb);

        if (options.cuePostFader)
            project.cuePostFader = true;

        for (const auto& edit : options.mixEdits)
        {
            auto mix = project.trackMix (edit.track);

            switch (edit.field)
            {
                case tools::MixEdit::Field::Level:    mix.setLevelDb (edit.value); break;
                case tools::MixEdit::Field::Balance:  mix.setBalance (edit.value); break;
                case tools::MixEdit::Field::Mute:     mix.mute = true; break;
                case tools::MixEdit::Field::Solo:     mix.solo = true; break;
                case tools::MixEdit::Field::Routing:  mix.routing = static_cast<model::TrackRouting> (edit.value); break;
                case tools::MixEdit::Field::PreFader: mix.tap = model::SeparateTap::PreFader; break;
                case tools::MixEdit::Field::Cue:      mix.cue = true; break;
            }

            project.setTrackMix (edit.track, mix);
        }

        return options.mixDemo || options.masterDb || options.cueDb || options.cuePostFader
               || ! options.mixEdits.empty() || options.hostOutputs != 0;
    }

    bool renderTestTones (const Options& options, const model::Project& project,
                          const render::RenderSettings& settings, render::OfflineRenderer& renderer, int& notes)
    {
        render::TestToneSettings tone;
        tone.bank = options.bank - 1;
        tone.pattern = options.pattern - 1;

        render::TestToneGenerator generator (project, tone);

        if (! renderer.render (settings, generator))
        {
            std::fprintf (stderr, "Rendu impossible avec ces reglages.\n");
            return false;
        }

        notes = generator.notesStarted();
        return true;
    }
}

int main (int argc, char** argv)
{
    Options options;

    if (! tools::parseOptions (argc, argv, options))
    {
        tools::printUsage();
        return 1;
    }

    if (! options.saveDemoFile.empty())
    {
        const auto bytes = model::saveProject (render::makeDemoProject());
        const bool saved = render::writeBinaryFile (options.saveDemoFile, bytes);
        std::printf ("%s %s\n", saved ? "Projet de demonstration ecrit :" : "Echec d'ecriture :",
                     options.saveDemoFile.string().c_str());
        return saved ? 0 : 1;
    }

    if (! model::isValidBank (options.bank - 1) || ! model::isValidPatternIndex (options.pattern - 1)
        || options.seconds <= 0.0 || options.seconds > 600.0
        || options.sampleRate < 8000.0 || options.sampleRate > 384000.0
        || options.blockSize < 1 || options.blockSize > 65536)
    {
        std::fprintf (stderr, "Reglages hors limites.\n");
        tools::printUsage();
        return 1;
    }

    model::Project project;

    if (options.projectFile.empty())
        project = render::makeDemoProject();
    else if (auto loaded = loadProjectFile (options.projectFile))
        project = std::move (*loaded);
    else
        return 1;

    project.setSelection ({ model::patternId (options.bank - 1, options.pattern - 1), {} });
    applyPatternOptions (options, project);

    if (applyMixOptions (options, project) && options.testTones)
        std::printf ("Attention : le generateur de test ne passe pas par le mixeur (reglages ignores).\n");

    render::RenderSettings settings;
    settings.sampleRate = options.sampleRate;
    settings.blockSize = options.blockSize;
    settings.seconds = options.seconds;
    settings.numChannels = kNumOutputChannels; // avec le bus Cue
    settings.bpm = options.bpm.value_or (project.tempo);

    render::OfflineRenderer renderer;
    int notes = 0;
    std::size_t midiEvents = 0;

    if (! (options.testTones ? renderTestTones (options, project, settings, renderer, notes)
                                   : tools::renderSamples (options, project, settings, renderer, notes, midiEvents)))
        return 1;

    const auto& output = renderer.output();
    const auto rate = static_cast<int> (options.sampleRate);

    const auto& played = project.pattern (options.bank - 1, options.pattern - 1);
    std::printf ("Rendu : %lld echantillons x %d canaux, %d blocs, %d notes, %.2f BPM\n",
                 static_cast<long long> (output.numFrames()), output.numChannels(),
                 renderer.blocksProcessed(), notes, settings.bpm);
    std::printf ("Pattern : %d pas, echelle x%g, swing %d %%\n", played.length,
                 model::scaleFactor (played.scale), played.swing);

    if (! options.testTones)
        std::printf ("MIDI : %zu messages (note on et note off)\n", midiEvents);
    std::printf ("Empreinte : %016llx\n", static_cast<unsigned long long> (render::fingerprint (output)));

    if (options.multichannel)
    {
        std::error_code error;
        std::filesystem::create_directories (options.outputDir, error);
        const auto file = options.outputDir / (options.prefix + "AllBuses.wav");

        if (error || ! render::writeMultichannelWav (output, file, rate, options.format))
        {
            std::fprintf (stderr, "Echec d'ecriture : %s\n", file.string().c_str());
            return 1;
        }

        std::printf ("Ecrit : %s\n", file.string().c_str());
        return 0;
    }

    const auto files = render::writeBusWavs (output, options.outputDir, options.prefix, rate, options.format);

    if (files.empty())
    {
        std::fprintf (stderr, "Echec d'ecriture dans %s\n", options.outputDir.string().c_str());
        return 1;
    }

    for (const auto& file : files)
        std::printf ("Ecrit : %s\n", file.string().c_str());

    return 0;
}
