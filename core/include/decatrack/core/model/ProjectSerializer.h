#pragma once

#include "Project.h"

#include <cstdint>
#include <span>
#include <vector>

namespace decatrack::model
{
    // Sérialisation versionnée d'un Project (thread message seulement).
    //
    // Format : « DTPJ » | u32 version du format | chunks (voir serial/ByteStream.h).
    // Seules les valeurs différentes du défaut sont écrites : un projet vide tient en quelques octets.
    //
    // Compatibilité :
    // - un chunk inconnu est ignoré, un chunk absent laisse la valeur par défaut ;
    // - un index hors limites (ex. piste 12 d'une version à 16 pistes) est ignoré ;
    // - un fichier d'une version plus ancienne est lu puis migré (migrateProject) ;
    // - un fichier d'une version plus récente est refusé, pour ne pas perdre de données en le
    //   réenregistrant.
    //
    // Les valeurs par défaut (Params.h, Pattern.h...) font partie du format : en changer une
    // demande d'incrémenter kProjectFormatVersion et d'ajouter la migration correspondante.

    inline constexpr std::uint32_t kProjectFormatVersion = 1;

    enum class LoadError
    {
        None,
        NotAProject,   // signature absente
        NewerVersion,  // fichier écrit par une version plus récente de DecaTrack
        Corrupt,       // données tronquées ou incohérentes
        Unreadable,    // fichier introuvable ou illisible (ouverture d'un fichier, module 2.12)
    };

    struct LoadResult
    {
        Project project;
        LoadError error = LoadError::None;
        std::uint32_t fileVersion = 0;

        bool ok() const noexcept { return error == LoadError::None; }
    };

    std::vector<std::uint8_t> saveProject (const Project& project);

    // En cas d'erreur, result.project est un projet par défaut.
    LoadResult loadProject (std::span<const std::uint8_t> bytes);
}
