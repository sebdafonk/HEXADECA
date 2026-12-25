#pragma once

// Options de la ligne de commande de decatrack_render.

#include <decatrack/core/model/MixSettings.h>
#include <decatrack/core/model/Pattern.h>
#include <decatrack/core/render/WavFile.h>

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace decatrack::tools
{
    // Réglage de mixeur demandé sur la ligne de commande (appliqué au projet avant le rendu).
    struct MixEdit
    {
        enum class Field { Level, Balance, Mute, Solo, Routing, PreFader, Cue };

        Field field = Field::Level;
        int track = 0;      // 0..kNumTracks-1
        float value = 0.0f; // dB, balance, ou model::TrackRouting
    };

    struct Options
    {
        std::filesystem::path projectFile;
        std::filesystem::path saveDemoFile;
        std::filesystem::path outputDir = "render";
        std::string prefix;
        int bank = 1;      // 1..kNumBanks (comme à l'écran)
        int pattern = 1;   // 1..kPatternsPerBank
        double seconds = 8.0;
        double sampleRate = 48000.0;
        int blockSize = 512;
        std::optional<double> bpm;
        render::WavSampleFormat format = render::WavSampleFormat::Pcm24;
        bool multichannel = false;
        std::vector<std::filesystem::path> samples; // --sample, dans l'ordre
        bool staticMachine = false;
        bool testTones = false; // --test-tones : générateur de test (sans voix ni mixeur)

        // Réglages du pattern joué, appliqués avant le rendu (sinon : ceux du projet).
        std::optional<int> swing;                         // --swing 50..75
        std::optional<model::PatternScale> scale;         // --scale 1/8 .. 2
        std::vector<std::pair<int, int>> trackLengths;    // --track-length piste:pas (piste 1..)

        // Mixeur, appliqué au projet avant le rendu (sinon : réglages du projet).
        bool mixDemo = false;                             // --mix-demo : render::applyDemoMix
        std::optional<float> masterDb;                    // --master dB
        std::optional<float> cueDb;                       // --cue-level dB : niveau du bus Cue
        bool cuePostFader = false;                        // --cue-post : Cue après fader (sinon avant)
        std::vector<MixEdit> mixEdits;                    // --level, --balance, --mute, --solo, --route, --pre-fader, --cue
        std::uint32_t hostOutputs = 0;                    // --host-output t : sorties activées « par l'hôte »
    };

    void printUsage();

    // false : option invalide ou --help (afficher l'aide).
    bool parseOptions (int argc, char** argv, Options& options);
}
