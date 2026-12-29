#include "ExportContext.h"

#include <decatrack/core/model/ProjectFile.h>
#include <decatrack/core/session/OctaCompliance.h>
#include <decatrack/core/session/PatternEditing.h>

#include <algorithm>
#include <cstdio>
#include <string_view>
#include <system_error>

// Export d'un projet en mode « Octatrack behaviour » : dossiers, samples, puis les 52 fichiers du
// projet (ExportSamples, ExportParts, ExportPatterns, ExportProject).
namespace decatrack::external
{
    namespace
    {
        namespace fs = std::filesystem;

        constexpr std::size_t kMaxNameLength = 16;

        bool folderIsFree (const fs::path& folder)
        {
            std::error_code error;

            if (! fs::exists (folder, error))
                return true;

            return fs::is_directory (folder, error) && fs::is_empty (folder, error);
        }

        // Ce que le projet porte et que les fichiers de la machine ne savent pas dire.
        void reportProject (const model::Project& project, SetExportReport& report)
        {
            const model::Project blank;
            bool separate = false, midiIn = false, mixed = false;

            for (int t = 0; t < kNumTracks; ++t)
            {
                const auto& mix = project.trackMix (t);
                separate = separate || mix.routing == model::TrackRouting::Separate || mix.routing == model::TrackRouting::Both
                           || mix.tap == model::SeparateTap::PreFader;
                midiIn = midiIn || project.trackMidiInput (t);
                mixed = mixed || mix.levelDb != 0.0f || mix.balance != 0.0f;
            }

            report.leave ("separate track outputs", separate ? 1 : 0);
            report.leave ("MIDI IN settings of tracks", midiIn ? 1 : 0);
            report.leave ("pattern chain (write an arrangement on the machine)", project.selection.chain.empty() ? 0 : 1);
            report.leave ("preset pool", project.pool->empty() ? 0 : 1);
            report.approximate ("mixer levels and balance: written to track level and AMP", mixed ? 1 : 0);
            report.approximate ("MASTER and CUE levels: check by ear",
                                project.masterLevelDb != blank.masterLevelDb || project.cueLevelDb != blank.cueLevelDb ? 1 : 0);
            report.approximate ("tempo below 30 BPM: written as 30", project.tempo < 30.0 ? 1 : 0);
            report.notes.push_back ("MAIN level is written 6 dB above MASTER (the import lowers it by as much).");
        }

        bool writeFile (const fs::path& file, const Bytes& bytes)
        {
            return model::writeFileAtomically (file, bytes);
        }

        // Le fichier de travail et sa sauvegarde, identiques.
        bool writePair (const fs::path& folder, const std::string& name, const Bytes& bytes)
        {
            return writeFile (folder / (name + ".work"), bytes) && writeFile (folder / (name + ".strd"), bytes);
        }

        std::string numbered (const char* base, int number)
        {
            char name[16] {};
            std::snprintf (name, sizeof (name), "%s%02d", base, number);
            return name;
        }

        Bytes bankFile (const model::Project& project, int b, const SamplePool& pool, bool os140, SetExportReport& report)
        {
            auto bytes = blankBank (os140);
            const std::size_t patternBytes = kSettingsOffset + (os140 ? kSettingsBytes140 : kSettingsBytes130);
            const std::size_t parts = kHeaderBytes + kSetPatterns * patternBytes;
            std::vector<TrackPlan> plans;

            // Les rapports des banks sans un seul trig (réglages d'origine) n'apportent rien.
            SetExportReport local;
            local.os140 = os140;
            writeParts (project, b, pool, bytes.data(), parts, plans, local);
            writePatterns (project, b, plans, bytes.data(), patternBytes, local);
            writeChecksum (bytes);

            report.banks += local.banks;
            report.patterns += local.patterns;
            report.trigs += local.trigs;
            report.midiTrigs += local.midiTrigs;
            report.parts += local.parts;
            report.scenes += local.scenes;

            if (local.banks > 0 || local.scenes > 0)
            {
                for (const auto& [what, count] : local.approximated)
                    report.approximate (what, count);
                for (const auto& [what, count] : local.left)
                    report.leave (what, count);
            }

            return bytes;
        }
    }

    std::string setFolderName (const std::string& projectName)
    {
        // Lettres accentuées courantes (UTF-8, second octet après 0xC3) -> lettre nue.
        constexpr std::string_view kAccents = "\x80\x82\x87\x88\x89\x8a\x8b\x8e\x8f\x94\x99\x9b\x9c"
                                              "\xa0\xa2\xa7\xa8\xa9\xaa\xab\xae\xaf\xb4\xb9\xbb\xbc";
        constexpr std::string_view kPlain = "AACEEEEIIOUUUaaceeeeiiouuu";
        std::string name;

        for (std::size_t i = 0; i < projectName.size(); ++i)
        {
            const auto c = static_cast<unsigned char> (projectName[i]);

            if (c >= 128)
            {
                char plain = '_';

                if (c == 0xc3 && i + 1 < projectName.size())
                    if (const auto at = kAccents.find (projectName[i + 1]); at != std::string_view::npos)
                        plain = kPlain[at];

                while (i + 1 < projectName.size() && (static_cast<unsigned char> (projectName[i + 1]) & 0xc0) == 0x80)
                    ++i;

                name += plain;
            }
            else if (c >= 32 && std::string_view ("<>:\"/\\|?*.").find (static_cast<char> (c)) == std::string_view::npos)
                name += static_cast<char> (c);
        }

        const auto first = name.find_first_not_of (' ');
        name = first == std::string::npos ? std::string() : name.substr (first, kMaxNameLength);

        while (! name.empty() && name.back() == ' ')
            name.pop_back();

        return name.empty() ? "PROJECT" : name;
    }

    SetExportResult exportSet (const model::Project& project, const fs::path& parent, const SetExportOptions& options)
    {
        SetExportResult result;
        auto& report = result.report;
        const auto fail = [&result] (SetExportError error)
        {
            result.error = error;
            return result;
        };

        if (! project.octatrack)
            return fail (SetExportError::NotOctaMode);

        if (! session::octaViolations (project).empty())
            return fail (SetExportError::NotCompliant);

        const auto name = setFolderName (project.name);
        result.setFolder = parent / name;

        for (int n = 2; ! folderIsFree (result.setFolder) && n < 1000; ++n)
            result.setFolder = parent / (name.substr (0, kMaxNameLength - 4) + " " + std::to_string (n));

        result.projectFolder = result.setFolder / name;
        const auto audio = result.setFolder / "AUDIO";
        std::error_code error;

        if (! folderIsFree (result.setFolder))
            return fail (SetExportError::CannotCreate);

        fs::create_directories (audio, error);

        if (! error)
            fs::create_directories (result.projectFolder, error);

        if (error)
            return fail (SetExportError::CannotCreate);

        // Avancement : un pas par slot rempli, puis par bank, puis la fin.
        SetExportProgress state;

        for (int slot = 0; slot < kSetSlots; ++slot)
            state.total += (project.flexSample (slot).empty() ? 0 : 1) + (project.staticSample (slot).empty() ? 0 : 1);

        state.total += kSetBanks + 1;

        const auto step = [&]
        {
            const bool carryOn = ! options.progress || options.progress (state);
            ++state.done;
            return carryOn;
        };

        report.os140 = project.patternTempo; // le format 1.30D ne note pas le tempo d'un pattern
        SamplePool pool;

        if (! writeAudioPool (project, audio, pool, report, step))
            return fail (SetExportError::Cancelled);

        for (int b = 0; b < kSetBanks; ++b)
        {
            if (! step())
                return fail (SetExportError::Cancelled);

            if (! writePair (result.projectFolder, numbered ("bank", b + 1), bankFile (project, b, pool, report.os140, report)))
                return fail (SetExportError::WriteFailed);
        }

        if (! step())
            return fail (SetExportError::Cancelled);

        bool written = writePair (result.projectFolder, "project", projectFile (project, pool, report.os140))
                       && writePair (result.projectFolder, "markers", markersFile (project, pool));
        const auto arrangement = blankArrangement();

        for (int a = 0; written && a < kArrangements; ++a)
            written = writePair (result.projectFolder, numbered ("arr", a + 1), arrangement);

        if (! written)
            return fail (SetExportError::WriteFailed);

        reportProject (project, report);

        for (const auto& other : options.alsoLeft)
            report.leave (other);

        return result;
    }

    std::string SetExportReport::text() const
    {
        std::string out = "Written:\n";
        const auto line = [&out] (int count, const char* what) { out += "  " + std::to_string (count) + " " + what + "\n"; };

        out += os140 ? "  project format: OS 1.40\n" : "  project format: OS 1.30D\n";
        line (banks, "bank(s) with trigs");
        line (patterns, "pattern(s) with trigs");
        line (trigs, "audio trig(s)");
        line (midiTrigs, "MIDI trig(s)");
        line (parts, "part(s) played");
        line (scenes, "scene(s)");
        line (samples, "sample(s) in AUDIO");
        line (converted, "of them converted to 44.1 kHz WAV");

        const auto files = [&out] (const char* title, const std::vector<std::string>& list)
        {
            if (list.empty())
                return;

            constexpr std::size_t kShown = 8;
            out += std::string ("\n") + title + ": " + std::to_string (list.size()) + "\n";

            for (std::size_t i = 0; i < list.size() && i < kShown; ++i)
                out += "  " + list[i] + "\n";

            if (list.size() > kShown)
                out += "  ...\n";
        };

        files ("Missing samples", missingSamples);
        files ("Samples that could not be written", failedSamples);

        const auto group = [&out] (const char* title, const std::map<std::string, int>& entries)
        {
            if (entries.empty())
                return;

            out += std::string ("\n") + title + ":\n";

            for (const auto& [what, count] : entries)
                out += "  " + what + (count > 1 ? " : " + std::to_string (count) : std::string()) + "\n";
        };

        group ("Approximated", approximated);
        group ("Left behind", left);

        if (! notes.empty())
        {
            out += "\n";

            for (const auto& note : notes)
                out += note + "\n";
        }

        return out;
    }
}
