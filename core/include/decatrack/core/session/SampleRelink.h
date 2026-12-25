#pragma once

#include "../model/Project.h"

#include <cstddef>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace decatrack::session
{
    // Samples introuvables d'un projet (module 2.12), après un déplacement de fichiers ou sur une
    // autre machine. Le projet garde leur chemin tant qu'on ne les relie pas : rien n'est perdu.
    // Jamais sur le thread audio (lit le disque) : thread message, ou thread d'import.

    struct MissingSample
    {
        model::MachineType machine = model::MachineType::Flex; // Flex ou Static
        int slot = 0;
        std::string file; // chemin du projet, UTF-8

        bool operator== (const MissingSample&) const = default;
    };

    std::vector<MissingSample> missingSamples (const model::Project& project);

    // Nombre maximal de fichiers examinés dans le dossier choisi.
    inline constexpr std::size_t kMaxScannedFiles = 100000;

    // Cherche chaque fichier de originals, par son nom, dans folder et ses sous-dossiers. Entre
    // plusieurs fichiers de même nom : celui dont les dossiers parents ressemblent le plus au chemin
    // d'origine, puis le premier par ordre alphabétique. Un résultat par original, vide : introuvable.
    // proceed (facultatif) reçoit de temps en temps le nombre de fichiers examinés ; false : arrêter
    // la recherche (les résultats sont alors partiels).
    std::vector<std::filesystem::path> findByName (const std::vector<std::filesystem::path>& originals,
                                                   const std::filesystem::path& folder,
                                                   const std::function<bool (std::size_t)>& proceed = {});

    // Relie chaque sample introuvable à ce que findByName trouve dans folder. Les réglages du slot
    // (slices, BPM) sont gardés. À appeler dans ProjectSession::perform. Renvoie le nombre de samples reliés.
    int relinkSamples (model::Project& project, const std::filesystem::path& folder);
}
