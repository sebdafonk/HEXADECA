#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <decatrack/core/model/OctaMode.h>
#include <decatrack/core/session/PresetTransfer.h>

#include <algorithm>

// Presets et kits : ouverture, liste et chargement. Enregistrement : EditorPresetSave.cpp ; pré-écoute :
// EditorPresetPreview.cpp ; tri et opérations : EditorPresetOps.cpp, EditorPresetEdit.cpp.
namespace decatrack
{
    namespace
    {
        using Browser = ui::PresetBrowser;

        juce::String utf8 (const std::string& text) { return juce::String::fromUTF8 (text.data(), (int) text.size()); }

        bool matches (const std::string& name, std::uint32_t tags, std::uint32_t filter, const juce::String& search)
        {
            return (tags & filter) == filter && (search.isEmpty() || utf8 (name).containsIgnoreCase (search));
        }
    }

    session::PresetLibrary DecaTrackEditor::presetLibrary()
    {
        const auto folder = processor.getSettings().presetLibrary();
        return session::PresetLibrary (std::filesystem::path (folder.getFullPathName().toWideCharPointer()));
    }

    void DecaTrackEditor::openPresets (session::LibraryKind kind, Browser::Mode mode)
    {
        closeBrowser(); // le navigateur de samples
        cancelStepHolds();
        releasePlayedKey();
        endPreview();

        auto& state = *presets;
        const bool otherKind = state.kind != kind || state.mode != mode;
        state.open = true;
        state.kind = kind;
        state.mode = mode;
        state.panel = Browser::Panel::None;
        state.marked.clear();
        state.search.clear();
        state.filter = 0;
        state.showAll = mode != Browser::Mode::Load && mode != Browser::Mode::Pool;

        if (otherKind)
            state.cursor = state.scroll = 0;

        refreshPresets();

        if (mode == Browser::Mode::Save) // sur le premier emplacement libre
            if (const int free = presetLibrary().firstFree (kind, state.bank); free >= 0)
                presetHighlight (free);

        preloadPreview();
        repaint();
    }

    void DecaTrackEditor::closePresets()
    {
        if (presets == nullptr || ! presets->open)
            return;

        releasePlayedKey();
        endPreview();
        presets->open = false;
        presets->panel = Browser::Panel::None;
        presets->confirmed = nullptr;
        repaint();
    }

    void DecaTrackEditor::refreshPresets()
    {
        auto& state = *presets;
        const int slot = state.current() != nullptr ? state.current()->slot : -1;
        state.rows.clear();

        if (state.mode == Browser::Mode::Pool)
        {
            for (int i = 0; i < (int) project.pool->size(); ++i)
            {
                const auto& preset = (*project.pool)[(std::size_t) i];

                if (matches (preset.name, preset.tags, state.filter, state.search))
                    state.rows.push_back ({ i, preset.name, preset.tags, false, false });
            }
        }
        else
        {
            const auto entries = presetLibrary().list (state.kind, state.bank);
            const bool everySlot = state.showAll && state.filter == 0 && state.search.isEmpty() && ! state.alphabetic;

            if (everySlot)
            {
                for (int i = 0; i < session::kPresetBankSlots; ++i)
                    state.rows.push_back ({ i, {}, 0, false, true });

                for (const auto& entry : entries)
                    state.rows[(std::size_t) entry.slot] = { entry.slot, entry.name, entry.tags, entry.locked, false };
            }
            else
            {
                for (const auto& entry : entries)
                    if (matches (entry.name, entry.tags, state.filter, state.search))
                        state.rows.push_back ({ entry.slot, entry.name, entry.tags, entry.locked, false });
            }
        }

        if (state.alphabetic)
            std::stable_sort (state.rows.begin(), state.rows.end(), [] (const ui::PresetRow& a, const ui::PresetRow& b)
            {
                return utf8 (a.name).compareIgnoreCase (utf8 (b.name)) < 0;
            });

        // La même ligne reste choisie, sinon la même position.
        const auto same = std::find_if (state.rows.begin(), state.rows.end(), [slot] (const ui::PresetRow& r) { return r.slot == slot; });
        const int count = (int) state.rows.size();
        state.cursor = same != state.rows.end() ? (int) (same - state.rows.begin())
                                                : juce::jlimit (0, juce::jmax (0, count - 1), state.cursor);
        state.scroll = juce::jlimit (juce::jmax (0, state.cursor - Browser::kRows + 1), juce::jmax (0, state.cursor), state.scroll);
        state.scroll = juce::jlimit (0, juce::jmax (0, count - Browser::kRows), state.scroll);
        repaint();
    }

    // Undo ou redo pendant que la réserve est montrée : ses lignes suivent le projet.
    void DecaTrackEditor::syncPoolRows()
    {
        const auto& state = *presets;

        if (state.open && state.mode == Browser::Mode::Pool && state.search.isEmpty() && state.filter == 0
            && state.rows.size() != project.pool->size())
            refreshPresets();
    }

    void DecaTrackEditor::presetHighlight (int index)
    {
        auto& state = *presets;

        if (state.rows.empty())
            return;

        const int next = juce::jlimit (0, (int) state.rows.size() - 1, index);
        const bool moved = next != state.cursor;
        state.cursor = next;
        state.scroll = juce::jlimit (juce::jmax (0, next - Browser::kRows + 1), next, state.scroll);

        if (moved)
            preloadPreview();

        repaint();
    }

    void DecaTrackEditor::presetScroll (int rows)
    {
        auto& state = *presets;
        state.scroll = juce::jlimit (0, juce::jmax (0, (int) state.rows.size() - Browser::kRows), state.scroll + rows);
        repaint();
    }

    void DecaTrackEditor::presetSetBank (int bank)
    {
        auto& state = *presets;
        state.bank = juce::jlimit (0, session::kPresetBanks - 1, bank);
        state.marked.clear();
        state.cursor = state.scroll = 0;
        state.rows.clear();
        refreshPresets();
        preloadPreview();
    }

    // ---- Chargement -----------------------------------------------------------------------------

    std::optional<model::Preset> DecaTrackEditor::rowPreset (int slot)
    {
        if (presets->mode != Browser::Mode::Pool)
            return presetLibrary().preset (presets->bank, slot);

        if (slot < 0 || slot >= (int) project.pool->size())
            return std::nullopt;

        return (*project.pool)[(std::size_t) slot];
    }

    void DecaTrackEditor::loadPreset (const model::Preset& preset)
    {
        endPreview();
        const auto ref = editRef();
        const int track = selectedTrack;
        bool placed = true;

        if (refuseMachine (track, preset.sound.machine))
            return;

        processor.editProject ("Load preset T" + std::to_string (track + 1),
                               [&] (model::Project& p) { placed = session::applyPreset (p, ref, track, preset); });
        refreshProject();
        refreshSample();
        showMessage ("T" + juce::String (track + 1) + (placed ? " : " + utf8 (preset.name) : juce::String (" : no free sample slot")));
    }

    void DecaTrackEditor::loadKit (const model::Kit& kit)
    {
        endPreview();
        const auto ref = editRef();
        const int part = pattern().partIndex;
        bool placed = true;

        if (refuseContent (session::blockedTrack (project, ref.bank, part, session::kitContent (project, kit)), "KIT NOT LOADED"))
            return;

        processor.editProject ("Load kit", [&] (model::Project& p) { placed = session::applyKit (p, ref.bank, part, kit); });
        refreshProject();
        refreshSample();
        showMessage ("PART " + juce::String (part + 1) + " : " + utf8 (kit.name) + (placed ? "" : "  (no free sample slot)"));
    }

    // Entrée, YES, double-clic : charger, enregistrer ici, ou cocher.
    void DecaTrackEditor::presetActivate()
    {
        auto& state = *presets;

        switch (state.panel)
        {
            case Browser::Panel::Sort:
            case Browser::Panel::Ops:
            case Browser::Panel::Bank:
            case Browser::Panel::CopyTo: pressPresetEntry (state.panelIndex); return;
            case Browser::Panel::Name:   presetNameEntered(); return;
            case Browser::Panel::Filter:
            case Browser::Panel::Search: state.panel = Browser::Panel::None; repaint(); return;
            case Browser::Panel::Tags:   applyPresetTags(); return;
            case Browser::Panel::Confirm:
            {
                const auto then = std::move (state.confirmed);
                state.confirmed = nullptr;
                state.panel = Browser::Panel::None;

                if (then)
                    then();

                repaint();
                return;
            }
            case Browser::Panel::None: break;
        }

        const auto* row = state.current();

        if (row == nullptr)
            return;

        if (state.mode == Browser::Mode::Save)
        {
            presetSaveDialog (row->slot);
            return;
        }

        if (row->empty)
        {
            showMessage ("Empty slot");
            return;
        }

        if (state.picking())
        {
            const auto found = std::find (state.marked.begin(), state.marked.end(), row->slot);

            if (found != state.marked.end())
                state.marked.erase (found);
            else
                state.marked.push_back (row->slot);

            repaint();
            return;
        }

        if (state.isPreset())
        {
            if (const auto preset = rowPreset (row->slot))
            {
                loadPreset (*preset);
                closePresets();
            }
        }
        else if (const auto kit = presetLibrary().kit (state.bank, row->slot))
        {
            loadKit (*kit);
            closePresets();
        }
    }

    // Échap, NO : ferme ce qui est posé sur la liste, puis la liste.
    void DecaTrackEditor::presetBack()
    {
        auto& state = *presets;

        if (state.panel == Browser::Panel::None)
        {
            closePresets();
            return;
        }

        if (state.panel == Browser::Panel::Search)
        {
            state.search.clear();
            refreshPresets();
        }

        state.panel = Browser::Panel::None;
        state.confirmed = nullptr;
        repaint();
    }

    void DecaTrackEditor::presetConfirm (const juce::String& question, std::function<void()> then)
    {
        presets->question = question;
        presets->confirmed = std::move (then);
        presets->panel = Browser::Panel::Confirm;
        repaint();
    }
}
