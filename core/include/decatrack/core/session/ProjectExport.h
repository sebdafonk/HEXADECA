#pragma once

#include "../model/Project.h"

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

// Export d'un projet dans un dossier : le fichier .dtpj et les samples utilisés (sous-dossier « Samples »),
// chemins relatifs : le dossier peut être déplacé ou copié. Jamais sur le thread audio ;
// dans le plugin, sur un thread à part.
namespace decatrack::session
{
    struct ExportProgress
    {
        int done = 0;  // samples traités
        int total = 0; // samples à traiter (fichiers distincts)
    };

    struct ExportResult
    {
        bool ok = false;                           // le .dtpj est écrit
        std::filesystem::path folder;              // dossier créé
        std::filesystem::path projectFile;         // .dtpj écrit
        int copied = 0;                            // samples copiés
        std::vector<std::string> missing;          // samples introuvables (chemins UTF-8) : gardés tels quels
        std::vector<std::string> failed;           // copies impossibles (chemins UTF-8)
        bool cancelled = false;
    };

    // Nom de fichier sûr (sans caractère interdit) ; « Project » si rien ne reste.
    std::string exportFileName (const std::string& projectName);

    // Crée parent/<nom> (suffixe « (2) », « (3) »... si le dossier existe déjà et n'est pas vide),
    // y copie les samples des slots Flex et Static, puis y écrit <nom>.dtpj. Un même fichier utilisé
    // par plusieurs slots n'est copié qu'une fois ; deux fichiers de même nom sont distingués.
    // progress : false pour abandonner (le dossier est alors laissé en l'état).
    ExportResult exportProject (const model::Project& project, const std::filesystem::path& parent,
                                const std::function<bool (const ExportProgress&)>& progress = {});
}
