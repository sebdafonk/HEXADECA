// decatrack_import : convertit un projet externe (dossier avec project.work et bankNN.work) en
// fichier DecaTrack, et affiche ce qui n'a pas été repris. Ne modifie pas les fichiers d'origine.

#include <decatrack/core/external/SetImport.h>
#include <decatrack/core/model/ProjectFile.h>

#include <cstdio>
#include <filesystem>
#include <string_view>

#ifdef _WIN32
int wmain (int argc, wchar_t** argv)
#else
int main (int argc, char** argv)
#endif
{
    using namespace decatrack;

    std::filesystem::path folder, output;
    external::ImportOptions options;

    for (int i = 1; i < argc; ++i)
    {
        const std::filesystem::path argument (argv[i]);
        const auto name = argument.string();

        if (name == "--audio" && i + 1 < argc)
            options.audioFolder = argv[++i];
        else if (name == "--samples" && i + 1 < argc)
            options.sampleFolders.emplace_back (argv[++i]);
        else if (name == "--out" && i + 1 < argc)
            output = argv[++i];
        else if (folder.empty() && name.rfind ("--", 0) != 0)
            folder = argument;
        else
        {
            folder.clear();
            break;
        }
    }

    if (folder.empty())
    {
        std::puts ("usage : decatrack_import <dossier du projet> [--audio <dossier AUDIO>] [--samples <dossier>]... [--out <fichier.dtpj>]");
        return 2;
    }

    const auto result = external::importProject (folder, options);

    if (! result.ok())
    {
        std::fputs (result.error == external::ImportError::NoProject ? "pas de project.work lisible dans ce dossier\n"
                                                                     : "aucun bank lisible dans ce dossier\n",
                    stderr);
        return 1;
    }

    std::fputs (result.report.text().c_str(), stdout);

    if (! output.empty())
    {
        if (! model::writeFileAtomically (output, model::encodeProject (result.project, output.parent_path())))
        {
            std::fputs ("écriture impossible\n", stderr);
            return 1;
        }

        std::puts ("\nProjet écrit.");
    }

    return 0;
}
