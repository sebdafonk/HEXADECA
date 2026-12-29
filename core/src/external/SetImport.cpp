#include "ImportContext.h"

#include <decatrack/core/model/OctaMode.h>
#include <decatrack/core/sample/AudioFileFormat.h>
#include <decatrack/core/session/PatternEditing.h>
#include <decatrack/core/session/SampleRelink.h>

#include <algorithm>
#include <cstdio>
#include <optional>
#include <span>

// Import d'un projet externe : fichiers, samples, puis banks (ImportParts, ImportPatterns).
namespace decatrack::external
{
    namespace
    {
        constexpr std::size_t kMaxSourceFileBytes = 8 * 1024 * 1024;

        std::optional<std::vector<std::uint8_t>> readFile (const std::filesystem::path& file)
        {
            sample::FileByteSource source (file);

            if (! source.isOpen() || source.size() > kMaxSourceFileBytes)
                return std::nullopt;

            std::vector<std::uint8_t> bytes (static_cast<std::size_t> (source.size()));

            if (! bytes.empty() && ! source.read (0, bytes.data(), bytes.size()))
                return std::nullopt;

            return bytes;
        }

        // Fichier de travail, sinon dernière sauvegarde.
        std::optional<std::vector<std::uint8_t>> readWorkFile (const std::filesystem::path& folder, const std::string& name)
        {
            auto bytes = readFile (folder / (name + ".work"));
            return bytes ? bytes : readFile (folder / (name + ".strd"));
        }

        std::filesystem::path audioPool (const std::filesystem::path& projectFolder, const std::filesystem::path& chosen)
        {
            if (chosen.empty())
                return projectFolder.parent_path() / "AUDIO";

            std::error_code error;
            const auto inside = chosen / "AUDIO";
            return std::filesystem::is_directory (inside, error) ? inside : chosen;
        }

        // Emplacement d'un sample : « ../AUDIO/x » est cherché dans le réservoir, sinon à côté du
        // projet. Introuvable : le chemin attendu (menu du projet > Localiser le retrouvera).
        std::filesystem::path locate (const std::string& stored, const std::filesystem::path& projectFolder,
                                      const std::filesystem::path& pool, bool& found)
        {
            const std::string prefix = "../AUDIO/";
            const bool inPool = stored.rfind (prefix, 0) == 0;
            const auto relative = session::pathFromUtf8 (inPool ? stored.substr (prefix.size()) : stored);
            const auto beside = (projectFolder / session::pathFromUtf8 (stored)).lexically_normal();
            const auto expected = (inPool ? pool / relative : beside).lexically_normal().make_preferred();

            std::error_code error;
            found = std::filesystem::is_regular_file (expected, error);

            if (found || ! std::filesystem::is_regular_file (beside, error))
                return expected;

            found = true;
            return std::filesystem::path (beside).make_preferred();
        }

        struct Located { std::filesystem::path file; bool found = false; };

        // Avancement vers ImportOptions::progress. Après un refus, plus aucun appel.
        class Progress
        {
        public:
            explicit Progress (const ImportOptions& o) : callback (o.progress) {}

            // Étape commencée ou avancée ; from..to : sa part de l'import. false : abandonner.
            bool report (ImportStage stage, int done, int total, float from, float to)
            {
                const float inside = total > 0 ? static_cast<float> (done) / static_cast<float> (total) : 0.0f;

                if (! cancelled && callback)
                    cancelled = ! callback ({ stage, done, total, from + (to - from) * inside });

                return ! cancelled;
            }

            bool cancelled = false;

        private:
            const std::function<bool (const ImportProgress&)>& callback;
        };

        constexpr float kLocateFrom = 0.05f, kSamplesFrom = 0.35f, kBanksFrom = 0.55f, kConvertFrom = 0.75f;

        // Chaque sample à sa place dans le Set ; les absents sont cherchés dans les dossiers donnés.
        std::vector<Located> locateAll (const std::vector<SetSample>& samples, const std::filesystem::path& projectFolder,
                                        const std::filesystem::path& pool,
                                        const std::vector<std::filesystem::path>& sampleFolders,
                                        const std::vector<std::pair<std::string, std::filesystem::path>>& known,
                                        Progress& progress)
        {
            std::vector<Located> located;

            for (const auto& s : samples)
            {
                Located l;
                l.file = locate (s.path, projectFolder, pool, l.found);

                // Trouvé lors d'un import précédent du même Set : pas de nouvelle recherche.
                if (! l.found)
                    for (const auto& [stored, file] : known)
                    {
                        std::error_code error;

                        if (stored == s.path && std::filesystem::is_regular_file (file, error))
                        {
                            l = { file, true };
                            break;
                        }
                    }

                located.push_back (std::move (l));
            }

            for (std::size_t f = 0; f < sampleFolders.size(); ++f)
            {
                std::vector<std::filesystem::path> missing;
                std::vector<std::size_t> indices;

                for (std::size_t i = 0; i < located.size(); ++i)
                    if (! located[i].found)
                    {
                        missing.push_back (located[i].file);
                        indices.push_back (i);
                    }

                if (missing.empty())
                    break;

                // La taille du dossier est inconnue : la barre avance d'un dossier à l'autre.
                const float share = (kSamplesFrom - kLocateFrom) / static_cast<float> (sampleFolders.size());
                const float from = kLocateFrom + share * static_cast<float> (f);
                const auto scanning = [&] (std::size_t scanned)
                {
                    return progress.report (ImportStage::Locate, static_cast<int> (scanned), 0, from, from);
                };

                if (! scanning (0))
                    break;

                auto found = session::findByName (missing, sampleFolders[f], scanning);

                for (std::size_t i = 0; i < found.size(); ++i)
                    if (! found[i].empty())
                        located[indices[i]] = { std::move (found[i]), true };
            }

            return located;
        }

        struct FileSize { std::int64_t frames = 0; double rate = 0.0; }; // longueur (trames) et fréquence d'un fichier

        FileSize sizeOf (const std::filesystem::path& file)
        {
            sample::FileByteSource source (file);

            if (! source.isOpen())
                return {};

            const auto info = sample::parseAudioFile (source);
            return info.valid && info.numFrames > 0 ? FileSize { info.numFrames, info.sampleRate } : FileSize {};
        }

        // Tempo d'origine : celui noté dans le projet, sinon déduit de la longueur en mesures de 4/4.
        float sampleTempo (const SetSample& s, const FileSize& size)
        {
            if (s.tempoTimes24 > 0)
                return static_cast<float> (s.tempoTimes24) / 24.0f;

            if (s.trimBarsTimes100 <= 0 || size.frames <= 0)
                return 0.0f;

            const double seconds = static_cast<double> (size.frames) / size.rate;
            const double beats = s.trimBarsTimes100 / 100.0 * 4.0;
            return static_cast<float> (beats * 60.0 / seconds);
        }

        // Trim, point de boucle et slices de markers.work, en fractions du fichier.
        void applyMarker (model::SampleSetup& setup, const SetMarker& marker, std::int64_t frames)
        {
            const auto fraction = [frames] (std::uint32_t frame)
            {
                return static_cast<float> (std::min<double> (static_cast<double> (frame) / static_cast<double> (frames), 1.0));
            };

            if (marker.trimEnd > 0)
            {
                setup.trimStart = fraction (marker.trimStart);
                setup.trimEnd = fraction (marker.trimEnd);
                setup.loopPoint = marker.loop != marker.trimStart ? fraction (marker.loop) : -1.0f;
            }

            for (const auto& s : marker.slices)
            {
                model::Slice slice;
                slice.start = fraction (s.start);
                slice.end = fraction (s.end);
                slice.loop = s.loop == 0xFFFFFFFFu ? -1.0f : fraction (s.loop);
                setup.points.push_back (slice);
            }

            setup.slices = static_cast<int> (setup.points.size());
        }

        void importSamples (ImportContext& context, const SetText& text, const std::vector<Located>& located,
                            std::span<const std::uint8_t> markers, Progress& progress)
        {
            auto& report = context.report;
            const int count = static_cast<int> (text.samples.size());

            for (std::size_t index = 0; index < text.samples.size(); ++index)
            {
                if (! progress.report (ImportStage::Samples, static_cast<int> (index), count, kSamplesFrom, kBanksFrom))
                    return;

                const auto& s = text.samples[index];
                const int slot = s.slot - 1;
                const auto machine = s.isStatic ? model::MachineType::Static : model::MachineType::Flex;
                const auto& [file, found] = located[index];
                const auto name = session::utf8FromPath (file);

                if (s.isStatic)
                    context.project.setStaticSample (slot, name);
                else
                    context.project.setFlexSample (slot, name);

                ++report.samples;

                if (! found)
                    report.missingSamples.push_back (s.path);

                // Réglages du slot : tempo, gain (demi-dB), modes de boucle et de stretch, trim et slices.
                const auto size = sizeOf (file);
                model::SampleSetup setup;
                setup.bpm = sampleTempo (s, size);
                setup.gainDb = static_cast<float> (s.gain - 48) * 0.5f;
                setup.loopMode = s.loopMode == 1 ? model::LoopMode::On : (s.loopMode == 2 ? model::LoopMode::PingPong : model::LoopMode::Off);

                if (s.timeStretch != 0 && setup.bpm > 0.0f)
                    setup.stretchMode = s.timeStretch == 3 ? model::StretchMode::Beat : model::StretchMode::Normal;

                if (SetMarker marker; parseMarker (markers, s.isStatic, slot, marker))
                {
                    if (size.frames > 0)
                    {
                        applyMarker (setup, marker, size.frames);
                        report.slicedSamples += marker.slices.empty() ? 0 : 1;
                    }
                    else
                        report.ignore ("trim and slices of missing samples", marker.trimEnd > 0 || ! marker.slices.empty() ? 1 : 0);
                }

                context.project.setSampleSetup (machine, slot, setup);
            }
        }
    }

    ImportResult importProject (const std::filesystem::path& projectFolder, const ImportOptions& options)
    {
        ImportResult result;
        Progress progress (options);

        const auto cancel = [&result]
        {
            result.error = ImportError::Cancelled;
            return result;
        };

        if (! progress.report (ImportStage::Project, 0, 0, 0.0f, kLocateFrom))
            return cancel();

        const auto bytes = readWorkFile (projectFolder, "project");
        std::optional<SetText> text;

        if (bytes)
            text = parseSetText ({ reinterpret_cast<const char*> (bytes->data()), bytes->size() });

        if (! text)
        {
            result.error = ImportError::NoProject;
            return result;
        }

        ImportContext context { result.project, result.report, text->masterTrack };
        context.octatrack = options.octatrack;
        auto folder = projectFolder.lexically_normal();

        if (! folder.has_filename()) // chemin terminé par un séparateur
            folder = folder.parent_path();

        result.project.name = session::utf8FromPath (folder.filename());
        result.project.setTempo (text->tempo);
        result.project.patternTempo = context.patternTempo = text->patternTempo;
        result.project.masterTrack = text->masterTrack && ! options.octatrack; // en mode : T8, par le mode
        importMixer (result.project, result.report, text->mixer);
        const auto markers = readWorkFile (folder, "markers");

        if (! progress.report (ImportStage::Locate, 0, 0, kLocateFrom, kSamplesFrom))
            return cancel();

        const auto located = locateAll (text->samples, folder, audioPool (folder, options.audioFolder),
                                        options.sampleFolders, options.knownSamples, progress);

        if (progress.cancelled)
            return cancel();

        for (std::size_t i = 0; i < text->samples.size(); ++i)
            if (located[i].found && ! text->samples[i].path.empty())
                result.locatedSamples.emplace_back (text->samples[i].path, located[i].file);

        importRecorderGains (result.project, *text);
        importSamples (context, *text, located,
                       markers ? std::span<const std::uint8_t> (*markers) : std::span<const std::uint8_t>(), progress);

        if (progress.cancelled)
            return cancel();

        int banks = 0, unreadable = 0;
        std::vector<LoadedBank> loaded; // les banks utilisés

        constexpr int kBanks = kSetBanks < model::kNumBanks ? kSetBanks : model::kNumBanks;

        for (int b = 0; b < kBanks; ++b)
        {
            if (! progress.report (ImportStage::Banks, b, kBanks, kBanksFrom, kConvertFrom))
                return cancel();

            char name[16];
            std::snprintf (name, sizeof (name), "bank%02d", b + 1);
            auto data = readWorkFile (folder, name);

            if (! data)
                continue;

            auto bank = SetBank::parse (std::move (*data));

            if (! bank)
            {
                ++unreadable;
                continue;
            }

            ++banks;

            const auto used = findUsedTracks (*bank, context.masterTrack);
            bool empty = true;

            for (const auto tracks : used)
                empty = empty && tracks == 0;

            if (! empty) // bank jamais utilisé : on garde les réglages par défaut de DecaTrack
                loaded.push_back ({ b, std::move (*bank), used });
        }

        importLevels (context, loaded, text->bank, text->pattern);

        const int toConvert = static_cast<int> (loaded.size());
        int converted = 0;

        for (const auto& b : loaded)
        {
            if (! progress.report (ImportStage::Convert, converted++, toConvert, kConvertFrom, 1.0f))
                return cancel();

            importParts (context, b.bank, b.index, b.used);
            importPatterns (context, b.bank, b.index);
        }

        if (banks == 0)
        {
            result.error = ImportError::NoBank;
            return result;
        }

        result.report.ignore ("unreadable banks", unreadable);

        if (options.octatrack)
        {
            // Les pistes laissées vierges par l'import passent en machine MIDI ; T8 est master.
            model::setOctaMode (result.project, true);
            // La master du Set est sur T8 ; hors du mode, elle reviendra sur la dernière piste.
            result.project.masterTrack = result.project.octaMasterFromLast = text->masterTrack;
            result.report.notes.push_back (text->masterTrack
                                               ? "Track 8 (master) imported as T8, master track in Octatrack behaviour."
                                               : "T8 is the master track in Octatrack behaviour: its samples do not play.");
        }
        else if (text->masterTrack)
            result.report.notes.push_back ("Track 8 (master) imported as T" + std::to_string (kNumTracks)
                                           + ", set as master track.");

        model::PatternSelection selection;
        selection.pattern = model::patternId (text->bank, text->pattern);
        result.project.setSelection (selection);

        if (! progress.report (ImportStage::Convert, toConvert, toConvert, kConvertFrom, 1.0f))
            return cancel();

        return result;
    }
}
