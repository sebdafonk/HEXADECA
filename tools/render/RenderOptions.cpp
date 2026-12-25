#include "RenderOptions.h"

#include <decatrack/core/Constants.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <iterator>
#include <cstdlib>
#include <string_view>
#include <string>
#include <type_traits>
#include <utility>

namespace decatrack::tools
{
    void printUsage()
    {
        std::printf (
            "Usage : decatrack_render [options]\n"
            "  --project <fichier>  projet HEXADECA (sinon : projet de demonstration)\n"
            "  --bank <1-16>        bank jouee (defaut 1)\n"
            "  --pattern <1-16>     pattern joue (defaut 1)\n"
            "  --seconds <s>        duree du rendu (defaut 8)\n"
            "  --rate <Hz>          frequence d'echantillonnage (defaut 48000)\n"
            "  --block <n>          taille de bloc (defaut 512)\n"
            "  --bpm <x>            tempo (defaut : tempo du projet)\n"
            "  --sample <wav|aif>   joue ce sample avec les voix (repetable : piste t = sample t modulo\n"
            "                       le nombre de samples). Sans --sample : samples du projet (--project), sinon kit de demo synthetique\n"
            "  --test-tones         generateur de test du module 0.4 (sans voix ni mixeur)\n"
            "  --static             samples en machine Static (streaming) au lieu de Flex (RAM)\n"
            "  --swing <50-75>      swing du pattern joue, en %% (50 : aucun)\n"
            "  --scale <x>          vitesse du pattern : 1/8, 1/4, 1/2, 3/4, 1, 3/2 ou 2\n"
            "  --track-length <t:n> longueur propre de la piste t (repetable), ex. 2:12\n"
            "Mixeur (pistes numerotees a partir de 1) :\n"
            "  --master <dB>        niveau du mix principal (-70 = silence .. +6)\n"
            "  --level <t:dB>       niveau de la piste t, ex. 2:-6 (repetable, idem ci-dessous)\n"
            "  --balance <t:x>      balance de la piste t, -1 (gauche) .. +1 (droite)\n"
            "  --mute <t>           coupe la piste t\n"
            "  --solo <t>           met la piste t en solo (cumulable)\n"
            "  --route <t:r>        routage : auto, main, sep ou both\n"
            "  --pre-fader <t>      sortie separee de la piste t prise avant fader\n"
            "  --cue <t>            envoie la piste t a la sortie Cue (bus Cue, repetable)\n"
            "  --cue-level <dB>     niveau du bus Cue (-70 = silence .. +6)\n"
            "  --cue-post           Cue pris apres fader (sinon avant : mute et solo ignores)\n"
            "  --host-output <t>    simule une sortie separee activee par l'hote (routage auto)\n"
            "  --mix-demo           reglages de mixeur de demonstration (rendu de reference)\n"
            "  --format <16|24|f32> format des WAV (defaut 24)\n"
            "  --multichannel       un seul WAV de %d canaux au lieu d'un WAV stereo par bus\n"
            "  --out <dossier>      dossier de sortie (defaut ./render)\n"
            "  --name <prefixe>     prefixe des fichiers\n"
            "  --save-demo <fichier> enregistre le projet de demonstration et quitte\n",
            kNumOutputChannels);
    }

    namespace
    {
        bool parseNumber (std::string_view text, double& value)
        {
            const std::string copy (text);
            char* end = nullptr;
            value = std::strtod (copy.c_str(), &end);
            return end != copy.c_str() && *end == '\0';
        }

        bool parseScale (std::string_view text, model::PatternScale& scale)
        {
            using model::PatternScale;
            constexpr std::pair<std::string_view, PatternScale> names[] = {
                { "1/8", PatternScale::OneEighth }, { "1/4", PatternScale::OneQuarter },
                { "1/2", PatternScale::Half }, { "3/4", PatternScale::ThreeQuarters },
                { "1", PatternScale::One }, { "3/2", PatternScale::ThreeHalves }, { "2", PatternScale::Two },
            };

            for (const auto& [name, value] : names)
            {
                if (text == name)
                {
                    scale = value;
                    return true;
                }
            }

            return false;
        }

        bool parseTrackLength (std::string_view text, std::pair<int, int>& trackLength)
        {
            const auto colon = text.find (':');
            double track = 0.0, steps = 0.0;

            if (colon == std::string_view::npos || ! parseNumber (text.substr (0, colon), track)
                || ! parseNumber (text.substr (colon + 1), steps))
                return false;

            trackLength = { static_cast<int> (track), static_cast<int> (steps) };
            return trackLength.first >= 1 && trackLength.first <= kNumTracks
                && trackLength.second >= 1 && trackLength.second <= model::kMaxSteps;
        }

        bool parseTrack (std::string_view text, int& track)
        {
            double value = 0.0;

            if (! parseNumber (text, value) || value < 1.0 || value > kNumTracks || value != static_cast<int> (value))
                return false;

            track = static_cast<int> (value) - 1;
            return true;
        }

        // "t:valeur" ; routing : la valeur est un nom de routage.
        bool parseMixEdit (std::string_view text, MixEdit::Field field, std::vector<MixEdit>& edits)
        {
            MixEdit edit;
            edit.field = field;

            const bool needsValue = field == MixEdit::Field::Level || field == MixEdit::Field::Balance
                                 || field == MixEdit::Field::Routing;
            const auto colon = text.find (':');

            if (! needsValue)
            {
                edits.push_back (edit);
                return parseTrack (text, edits.back().track);
            }

            if (colon == std::string_view::npos || ! parseTrack (text.substr (0, colon), edit.track))
                return false;

            const auto value = text.substr (colon + 1);
            double number = 0.0;

            if (field == MixEdit::Field::Routing)
            {
                constexpr std::pair<std::string_view, model::TrackRouting> names[] = {
                    { "auto", model::TrackRouting::Auto }, { "main", model::TrackRouting::Main },
                    { "sep", model::TrackRouting::Separate }, { "both", model::TrackRouting::Both },
                };

                const auto* found = std::find_if (std::begin (names), std::end (names),
                                                  [&] (const auto& n) { return n.first == value; });
                if (found == std::end (names))
                    return false;

                edit.value = static_cast<float> (found->second);
            }
            else if (parseNumber (value, number))
                edit.value = static_cast<float> (number);
            else
                return false;

            edits.push_back (edit);
            return true;
        }
    }

    bool parseOptions (int argc, char** argv, Options& options)
    {
        for (int i = 1; i < argc; ++i)
        {
            const std::string_view arg (argv[i]);
            const bool hasValue = i + 1 < argc;
            double number = 0.0;

            auto takeNumber = [&] (auto& target) -> bool
            {
                if (! hasValue || ! parseNumber (argv[++i], number))
                    return false;

                target = static_cast<std::remove_reference_t<decltype (target)>> (number);
                return true;
            };

            if (arg == "--multichannel") { options.multichannel = true; continue; }
            if (arg == "--static") { options.staticMachine = true; continue; }
            if (arg == "--test-tones") { options.testTones = true; continue; }
            if (arg == "--mix-demo") { options.mixDemo = true; continue; }
            if (arg == "--help" || arg == "-h") return false;

            bool ok = hasValue;

            if (arg == "--project" && hasValue) options.projectFile = argv[++i];
            else if (arg == "--save-demo" && hasValue) options.saveDemoFile = argv[++i];
            else if (arg == "--out" && hasValue) options.outputDir = argv[++i];
            else if (arg == "--name" && hasValue) options.prefix = argv[++i];
            else if (arg == "--sample" && hasValue) options.samples.emplace_back (argv[++i]);
            else if (arg == "--bank") ok = takeNumber (options.bank);
            else if (arg == "--pattern") ok = takeNumber (options.pattern);
            else if (arg == "--seconds") ok = takeNumber (options.seconds);
            else if (arg == "--rate") ok = takeNumber (options.sampleRate);
            else if (arg == "--block") ok = takeNumber (options.blockSize);
            else if (arg == "--bpm") { double bpm = 0.0; ok = takeNumber (bpm); options.bpm = bpm; }
            else if (arg == "--swing")
            {
                int swing = 0;
                ok = takeNumber (swing) && swing >= model::kMinSwing && swing <= model::kMaxSwing;
                options.swing = swing;
            }
            else if (arg == "--scale" && hasValue)
            {
                model::PatternScale scale {};
                ok = parseScale (argv[++i], scale);
                options.scale = scale;
            }
            else if (arg == "--track-length" && hasValue)
            {
                std::pair<int, int> trackLength;
                ok = parseTrackLength (argv[++i], trackLength);
                options.trackLengths.push_back (trackLength);
            }
            else if (arg == "--master") { float db = 0.0f; ok = takeNumber (db); options.masterDb = db; }
            else if (arg == "--level" && hasValue) ok = parseMixEdit (argv[++i], MixEdit::Field::Level, options.mixEdits);
            else if (arg == "--balance" && hasValue) ok = parseMixEdit (argv[++i], MixEdit::Field::Balance, options.mixEdits);
            else if (arg == "--mute" && hasValue) ok = parseMixEdit (argv[++i], MixEdit::Field::Mute, options.mixEdits);
            else if (arg == "--solo" && hasValue) ok = parseMixEdit (argv[++i], MixEdit::Field::Solo, options.mixEdits);
            else if (arg == "--route" && hasValue) ok = parseMixEdit (argv[++i], MixEdit::Field::Routing, options.mixEdits);
            else if (arg == "--pre-fader" && hasValue) ok = parseMixEdit (argv[++i], MixEdit::Field::PreFader, options.mixEdits);
            else if (arg == "--cue" && hasValue) ok = parseMixEdit (argv[++i], MixEdit::Field::Cue, options.mixEdits);
            else if (arg == "--cue-level") { float db = 0.0f; ok = takeNumber (db); options.cueDb = db; }
            else if (arg == "--cue-post") options.cuePostFader = true;
            else if (arg == "--host-output" && hasValue)
            {
                int track = 0;
                ok = parseTrack (argv[++i], track);
                options.hostOutputs |= std::uint32_t { 1 } << (ok ? track : 0);
            }
            else if (arg == "--format" && hasValue)
            {
                const std::string_view f (argv[++i]);
                if (f == "16") options.format = render::WavSampleFormat::Pcm16;
                else if (f == "24") options.format = render::WavSampleFormat::Pcm24;
                else if (f == "f32") options.format = render::WavSampleFormat::Float32;
                else ok = false;
            }
            else ok = false;

            if (! ok)
            {
                std::fprintf (stderr, "Option invalide : %s\n", argv[i]);
                return false;
            }
        }

        return true;
    }
}
