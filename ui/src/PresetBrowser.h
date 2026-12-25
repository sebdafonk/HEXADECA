#pragma once

#include <decatrack/core/session/PresetLibrary.h>
#include <juce_core/juce_core.h>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

// État du navigateur de presets et de kits (façade matérielle). Gestes : EditorPresets.cpp et
// EditorPresetOps.cpp ; dessin et souris : hardware/HardwarePresets.cpp et HardwarePresetInput.cpp.
namespace decatrack::ui
{
    struct PresetRow
    {
        int slot = 0; // emplacement de la bank, ou rang dans la réserve
        std::string name;
        std::uint32_t tags = 0;
        bool locked = false, empty = false;
    };

    // Lignes des panneaux de tri (à gauche) et d'opérations (à droite).
    enum class PresetAction
    {
        AddToPool, SelectBank, Sort, Filter, Search, ShowAll,
        Load, CopyToBank, SaveHere, Rename, EditTags, Delete, SelectAll, SelectUnused, DeselectAll, Protect, LoadToEmpty,
        Bank // une bank (A..H) : SELECT BANK et COPY TO BANK
    };

    struct PresetEntry
    {
        PresetAction action = PresetAction::Sort;
        juce::String label;
        int bank = -1;
    };

    struct PresetBrowser
    {
        enum class Mode { Load, Save, Manage, Pool };

        // Ce qui est posé sur la liste. Name : nom (et étiquettes) à enregistrer ou à renommer.
        enum class Panel { None, Sort, Ops, Bank, CopyTo, Filter, Tags, Confirm, Search, Name };

        static constexpr int kRows = 10;

        bool open = false;
        session::LibraryKind kind = session::LibraryKind::Preset;
        Mode mode = Mode::Load;
        int bank = 0;

        std::vector<PresetRow> rows; // triées et filtrées
        std::vector<int> marked;     // emplacements cochés (MANAGE, POOL)
        int cursor = 0, scroll = 0;

        bool alphabetic = false, showAll = false;
        std::uint32_t filter = 0; // étiquettes demandées
        juce::String search;

        Panel panel = Panel::None;
        int panelIndex = 0;

        juce::String name;       // saisi dans Name
        std::uint32_t tags = 0;  // Name et Tags
        bool saving = false;     // Name : enregistrer (sinon renommer)
        int target = -1;         // emplacement visé par Name

        juce::String question;           // Confirm
        std::function<void()> confirmed; // YES

        int loaded = -1; // ligne dont les samples sont chargés pour la pré-écoute

        bool picking() const noexcept { return mode == Mode::Manage || mode == Mode::Pool; }
        bool isPreset() const noexcept { return kind == session::LibraryKind::Preset; }

        const PresetRow* current() const noexcept
        {
            return cursor >= 0 && cursor < static_cast<int> (rows.size()) ? &rows[static_cast<std::size_t> (cursor)] : nullptr;
        }
    };
}
