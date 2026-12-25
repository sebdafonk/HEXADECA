#include <decatrack/core/external/MissingSamples.h>

#include <decatrack/core/session/PatternEditing.h>

#include <algorithm>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

namespace decatrack::external
{
    bool appendMissingSamples (const std::filesystem::path& logFile, const ImportReport& report,
                               const std::filesystem::path& projectFolder, std::string_view date)
    {
        std::error_code error;
        std::filesystem::create_directories (logFile.parent_path(), error);

        std::ofstream out (logFile, std::ios::app);

        if (! out)
            return false;

        std::vector<std::string> paths; // un même fichier peut remplir plusieurs slots

        for (const auto& path : report.missingSamples)
            if (std::find (paths.begin(), paths.end(), path) == paths.end())
                paths.push_back (path);

        out << "=== " << date << " - " << session::utf8FromPath (projectFolder) << " ===\n";
        out << "Missing samples: " << (paths.empty() ? std::string ("none") : std::to_string (paths.size())) << '\n';

        for (const auto& path : paths)
            out << "  " << path << '\n';

        out << '\n';
        out.flush();
        return out.good();
    }
}
