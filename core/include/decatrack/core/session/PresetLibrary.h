#pragma once

#include "../model/Preset.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

// Bibliothèque de presets et de kits sur le disque, commune à tous les projets : huit banks (A..H) de
// 256 emplacements de chaque sorte.
//
//   <root>/Presets/A/001.hxpreset     <root>/Kits/A/001.hxkit     <root>/Samples/...
//
// Les samples sont copiés dans Samples : un preset reste lisible si les fichiers d'origine bougent.
// Thread message seulement.
namespace decatrack::session
{
    inline constexpr int kPresetBanks = 8;
    inline constexpr int kPresetBankSlots = 256;

    enum class LibraryKind { Preset, Kit };

    struct LibraryEntry
    {
        int slot = 0; // 0..kPresetBankSlots - 1
        std::string name;
        std::uint32_t tags = 0;
        bool locked = false;
        int tracks = 0; // kit : pistes réglées
    };

    enum class LibraryStatus
    {
        Ok,
        SampleNotCopied, // enregistré, mais un sample introuvable garde son chemin d'origine
        Protected,       // emplacement protégé : rien n'a changé
        Empty,           // emplacement vide ou illisible
        BankFull,
        WriteFailed,
    };

    class PresetLibrary
    {
    public:
        explicit PresetLibrary (std::filesystem::path root);

        const std::filesystem::path& root() const noexcept { return folder; }
        std::filesystem::path fileOf (LibraryKind kind, int bank, int slot) const;
        bool occupied (LibraryKind kind, int bank, int slot) const;

        // Emplacements occupés de la bank, dans l'ordre (les fichiers illisibles sont ignorés).
        std::vector<LibraryEntry> list (LibraryKind kind, int bank) const;

        std::optional<model::Preset> preset (int bank, int slot) const;
        std::optional<model::Kit> kit (int bank, int slot) const;

        // Enregistre et copie les samples dans la bibliothèque ; refusé sur un emplacement protégé.
        LibraryStatus savePreset (int bank, int slot, model::Preset preset);
        LibraryStatus saveKit (int bank, int slot, model::Kit kit);

        LibraryStatus remove (LibraryKind kind, int bank, int slot);
        LibraryStatus rename (LibraryKind kind, int bank, int slot, const std::string& name);
        LibraryStatus setTags (int bank, int slot, std::uint32_t tags);
        LibraryStatus setProtected (LibraryKind kind, int bank, int slot, bool locked);

        int firstFree (LibraryKind kind, int bank) const; // -1 : bank pleine

        // Copie dans le premier emplacement libre d'une bank (la copie n'est pas protégée).
        LibraryStatus copyToBank (LibraryKind kind, int bank, int slot, int destinationBank);

    private:
        // Le fichier rangé dans Samples (copié au besoin) ; false : impossible, chemin inchangé.
        bool storeSample (std::string& file) const;
        LibraryStatus write (LibraryKind kind, int bank, int slot, const std::vector<std::uint8_t>& bytes) const;

        std::filesystem::path folder;
    };
}
