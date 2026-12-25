#include <decatrack/core/session/PatternEditing.h>
#include <decatrack/core/session/SampleRelink.h>

#include <algorithm>
#include <map>
#include <system_error>

namespace decatrack::session
{
    namespace
    {
        // Nom de fichier comparable : Windows ignore la casse (lettres ASCII seulement ici).
        std::string key (const std::filesystem::path& name)
        {
            auto text = utf8FromPath (name);

            for (auto& c : text)
                if (c >= 'A' && c <= 'Z')
                    c = static_cast<char> (c - 'A' + 'a');

            return text;
        }

        // Nombre de dossiers et nom identiques en partant de la fin.
        int commonTail (const std::filesystem::path& a, const std::filesystem::path& b)
        {
            std::vector<std::string> left, right;

            for (const auto& part : a)
                left.push_back (key (part));

            for (const auto& part : b)
                right.push_back (key (part));

            int count = 0;

            while (static_cast<std::size_t> (count) < std::min (left.size(), right.size())
                   && left[left.size() - 1 - static_cast<std::size_t> (count)]
                          == right[right.size() - 1 - static_cast<std::size_t> (count)])
                ++count;

            return count;
        }

        bool isFile (const std::string& file)
        {
            std::error_code error;
            return std::filesystem::is_regular_file (pathFromUtf8 (file), error);
        }
    }

    std::vector<MissingSample> missingSamples (const model::Project& project)
    {
        std::vector<MissingSample> missing;

        const auto check = [&] (model::MachineType machine, const auto& files)
        {
            for (std::size_t slot = 0; slot < files.size(); ++slot)
                if (! files[slot].empty() && ! isFile (files[slot]))
                    missing.push_back ({ machine, static_cast<int> (slot), files[slot] });
        };

        check (model::MachineType::Flex, project.samples->flex);
        check (model::MachineType::Static, project.samples->statics);
        return missing;
    }

    std::vector<std::filesystem::path> findByName (const std::vector<std::filesystem::path>& originals,
                                                   const std::filesystem::path& folder,
                                                   const std::function<bool (std::size_t)>& proceed)
    {
        std::vector<std::filesystem::path> result (originals.size());

        if (originals.empty())
            return result;

        std::map<std::string, std::vector<std::filesystem::path>> found; // nom -> fichiers trouvés

        for (const auto& original : originals)
            found[key (original.filename())] = {};

        namespace fs = std::filesystem;
        std::error_code error;
        std::size_t scanned = 0;

        for (fs::recursive_directory_iterator it (folder, fs::directory_options::skip_permission_denied, error), end;
             ! error && it != end && scanned < kMaxScannedFiles; it.increment (error))
        {
            std::error_code ignored;

            if (! it->is_regular_file (ignored))
                continue;

            if (++scanned % 64 == 0 && proceed && ! proceed (scanned))
                break;

            if (const auto match = found.find (key (it->path().filename())); match != found.end())
                match->second.push_back (it->path());
        }

        for (std::size_t i = 0; i < originals.size(); ++i)
        {
            auto candidates = found[key (originals[i].filename())];

            if (candidates.empty())
                continue;

            std::sort (candidates.begin(), candidates.end());
            const auto* best = &candidates.front();

            for (const auto& candidate : candidates)
                if (commonTail (candidate, originals[i]) > commonTail (*best, originals[i]))
                    best = &candidate;

            result[i] = *best;
            result[i].make_preferred();
        }

        return result;
    }

    int relinkSamples (model::Project& project, const std::filesystem::path& folder)
    {
        const auto missing = missingSamples (project);
        std::vector<std::filesystem::path> originals;

        for (const auto& sample : missing)
            originals.push_back (pathFromUtf8 (sample.file));

        const auto found = findByName (originals, folder);
        int count = 0;

        for (std::size_t i = 0; i < missing.size(); ++i)
        {
            if (found[i].empty())
                continue;

            const auto& sample = missing[i];
            const auto setup = project.sampleSetup (sample.machine, sample.slot);
            const auto file = utf8FromPath (found[i]);

            if (sample.machine == model::MachineType::Flex)
                project.setFlexSample (sample.slot, file);
            else
                project.setStaticSample (sample.slot, file);

            project.setSampleSetup (sample.machine, sample.slot, setup);
            ++count;
        }

        return count;
    }
}
