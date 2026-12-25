#pragma once

#include "ProjectSerializer.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace decatrack::model
{
    // Fichiers de projet et état rendu à l'hôte (module 2.12). Thread message seulement.
    //
    // Les deux sont le format DTPJ de ProjectSerializer.h, suivi de chunks que loadProject ignore :
    //   SREL  chemin relatif au dossier du projet d'un sample rangé dans ce dossier (ou dessous) :
    //         le dossier peut être déplacé ou copié avec ses samples ;
    //   PFIL  (état hôte seulement) fichier du projet ouvert, et modifications non enregistrées.

    inline constexpr const char* kProjectFileExtension = ".dtpj";
    inline constexpr std::size_t kMaxProjectFileBytes = 64 * 1024 * 1024;

    // Fichier auquel le projet en cours est relié.
    struct ProjectLink
    {
        std::string file;    // UTF-8 ; vide : jamais enregistré
        bool unsaved = true; // des modifications ne sont pas dans ce fichier
    };

    // Projet destiné à un fichier rangé dans folder (vide : pas de chemins relatifs).
    std::vector<std::uint8_t> encodeProject (const Project& project, const std::filesystem::path& folder);

    // Lecture : un sample présent dans folder à son chemin relatif remplace le chemin d'origine (ses
    // réglages sont gardés) ; sinon le chemin d'origine est gardé, même introuvable.
    LoadResult decodeProject (std::span<const std::uint8_t> bytes, const std::filesystem::path& folder);

    // État pour l'hôte : projet et fichier relié. Sans fichier et avec des modifications non
    // enregistrées, les octets sont ceux de saveProject.
    std::vector<std::uint8_t> encodeState (const Project& project, const ProjectLink& link);

    struct StateResult
    {
        LoadResult result;
        ProjectLink link; // sans PFIL : pas de fichier, modifications non enregistrées
    };

    StateResult decodeState (std::span<const std::uint8_t> bytes);

    // Écrit à côté puis renomme : un fichier existant n'est jamais laissé à moitié écrit.
    bool writeFileAtomically (const std::filesystem::path& file, std::span<const std::uint8_t> bytes);

    // Vide : fichier illisible, ou plus gros que kMaxProjectFileBytes.
    std::optional<std::vector<std::uint8_t>> readProjectBytes (const std::filesystem::path& file);
}
