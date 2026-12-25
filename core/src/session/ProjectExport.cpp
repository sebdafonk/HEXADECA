#include <decatrack/core/session/PatternEditing.h>
#include <decatrack/core/session/ProjectExport.h>

#include <decatrack/core/Constants.h>
#include <decatrack/core/model/ProjectFile.h>

#include <algorithm>
#include <map>
#include <string_view>
#include <system_error>

// Export d'un projet avec ses samples (menu du projet > Export).
namespace decatrack::session
{
    namespace
    {
        namespace fs = std::filesystem;

        constexpr const char* kSamplesFolder = "Samples";

        bool folderIsFree (const fs::path& folder)
        {
            std::error_code error;

            if (! fs::exists (folder, error))
                return true;

            return fs::is_directory (folder, error) && fs::is_empty (folder, error);
        }

        // Un nom libre dans le dossier des samples : « kick.wav », « kick (2).wav »...
        fs::path freeName (const fs::path& file, const std::map<fs::path, fs::path>& taken)
        {
            const auto stem = file.stem().string();
            const auto extension = file.extension().string();
            auto candidate = file.filename();

            for (int n = 2;; ++n)
            {
                const bool used = std::any_of (taken.begin(), taken.end(), [&] (const auto& entry)
                {
                    return entry.second == candidate;
                });

                if (! used)
                    return candidate;

                candidate = fs::path (stem + " (" + std::to_string (n) + ")" + extension);
            }
        }
    }

    std::string exportFileName (const std::string& projectName)
    {
        std::string name;

        for (const char c : projectName)
            if (static_cast<unsigned char> (c) >= 32 && std::string_view ("<>:\"/\\|?*").find (c) == std::string_view::npos)
                name += c;

        while (! name.empty() && (name.back() == ' ' || name.back() == '.'))
            name.pop_back();

        const auto first = name.find_first_not_of (' ');
        name = first == std::string::npos ? std::string() : name.substr (first);
        return name.empty() ? "Project" : name;
    }

    ExportResult exportProject (const model::Project& project, const fs::path& parent,
                                const std::function<bool (const ExportProgress&)>& progress)
    {
        ExportResult result;
        const auto name = exportFileName (project.name);
        std::error_code error;

        auto folder = parent / pathFromUtf8 (name);

        for (int n = 2; ! folderIsFree (folder) && n < 1000; ++n)
            folder = parent / pathFromUtf8 (name + " (" + std::to_string (n) + ")");

        const auto samplesFolder = folder / kSamplesFolder;
        fs::create_directories (samplesFolder, error);

        if (error)
            return result;

        result.folder = folder;

        // Fichiers distincts, dans l'ordre des slots.
        std::vector<fs::path> sources;
        const auto collect = [&] (const std::string& stored)
        {
            if (stored.empty())
                return;

            const auto path = pathFromUtf8 (stored);

            if (std::find (sources.begin(), sources.end(), path) == sources.end())
                sources.push_back (path);
        };

        for (int slot = 0; slot < kNumFlexSlots; ++slot)
            collect (project.flexSample (slot));

        for (int slot = 0; slot < kNumStaticSlots; ++slot)
            collect (project.staticSample (slot));

        for (const auto& preset : *project.pool)
            collect (preset.sample.file);

        ExportProgress state;
        state.total = static_cast<int> (sources.size());
        std::map<fs::path, fs::path> destination; // source -> chemin dans le dossier de l'export
        std::map<fs::path, fs::path> names;        // source -> nom de fichier choisi

        for (const auto& source : sources)
        {
            if (progress && ! progress (state))
            {
                result.cancelled = true;
                return result;
            }

            ++state.done;

            if (! fs::is_regular_file (source, error))
            {
                result.missing.push_back (utf8FromPath (source));
                continue;
            }

            const auto target = samplesFolder / freeName (source, names);
            fs::copy_file (source, target, fs::copy_options::overwrite_existing, error);

            if (error)
            {
                result.failed.push_back (utf8FromPath (source));
                continue;
            }

            names[source] = target.filename();
            destination[source] = target;
            ++result.copied;
        }

        if (progress && ! progress (state))
        {
            result.cancelled = true;
            return result;
        }

        // Le projet exporté pointe sur les copies ; ce qui manque garde son chemin d'origine.
        auto exported = project;
        exported.name = utf8FromPath (folder.filename());
        exported.sampleFolders.clear();

        const auto retarget = [&] (const std::string& stored) -> std::string
        {
            const auto found = destination.find (pathFromUtf8 (stored));
            return found == destination.end() ? std::string() : utf8FromPath (found->second);
        };

        // Changer le fichier d'un slot remet ses réglages à zéro : on les rétablit.
        for (int slot = 0; slot < kNumFlexSlots; ++slot)
            if (const auto copy = retarget (project.flexSample (slot)); ! copy.empty())
            {
                const auto setup = project.sampleSetup (model::MachineType::Flex, slot);
                exported.setFlexSample (slot, copy);
                exported.setSampleSetup (model::MachineType::Flex, slot, setup);
            }

        for (int slot = 0; slot < kNumStaticSlots; ++slot)
            if (const auto copy = retarget (project.staticSample (slot)); ! copy.empty())
            {
                const auto setup = project.sampleSetup (model::MachineType::Static, slot);
                exported.setStaticSample (slot, copy);
                exported.setSampleSetup (model::MachineType::Static, slot, setup);
            }

        for (std::size_t i = 0; i < project.pool->size(); ++i)
            if (const auto copy = retarget ((*project.pool)[i].sample.file); ! copy.empty())
                exported.pool.edit()[i].sample.file = copy;

        result.projectFile = folder / pathFromUtf8 (name + model::kProjectFileExtension);
        result.ok = model::writeFileAtomically (result.projectFile, model::encodeProject (exported, folder));
        return result;
    }
}
