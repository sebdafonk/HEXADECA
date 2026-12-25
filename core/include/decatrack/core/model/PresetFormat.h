#pragma once

#include "Preset.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <vector>

// Format d'un preset et d'un kit (fichiers de la bibliothèque, réserve d'un projet). Thread message.
//
// C'est un petit projet DTPJ : le son dans la part 1 de la bank A, ses samples dans les slots, le nom
// du projet ; suivi d'un chunk PSET (preset) ou KSET (kit). Les réglages des samples, les nouveaux
// paramètres et la tolérance aux versions sont ainsi ceux des projets.
namespace decatrack::model
{
    // root : un sample rangé dans ce dossier (ou dessous) est retrouvé à son chemin relatif, la
    // bibliothèque peut donc être déplacée. Vide : chemins gardés tels quels.
    std::vector<std::uint8_t> encodePreset (const Preset& preset, const std::filesystem::path& root);
    std::vector<std::uint8_t> encodeKit (const Kit& kit, const std::filesystem::path& root);

    // Vide : pas un preset (ou un kit), ou données abîmées.
    std::optional<Preset> decodePreset (std::span<const std::uint8_t> bytes, const std::filesystem::path& root);
    std::optional<Kit> decodeKit (std::span<const std::uint8_t> bytes, const std::filesystem::path& root);
}
