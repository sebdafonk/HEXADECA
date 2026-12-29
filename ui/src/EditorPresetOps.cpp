#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <decatrack/core/model/OctaMode.h>
#include <decatrack/core/session/PresetTransfer.h>

#include <algorithm>

// Presets et kits : panneaux de tri et d'opérations, et clavier. Modifications : EditorPresetEdit.cpp.
namespace decatrack
{
    namespace
    {
        using Browser = ui::PresetBrowser;
        using Action = ui::PresetAction;

        juce::String utf8 (const std::string& text) { return juce::String::fromUTF8 (text.data(), (int) text.size()); }

        juce::String count (int n, const char* what) { return juce::String (n) + " " + what + (n > 1 ? "s" : ""); }
    }

    std::vector<ui::PresetEntry> DecaTrackEditor::presetEntries() const
    {
        const auto& state = *presets;
        const bool pool = state.mode == Browser::Mode::Pool;
        const bool preset = state.isPreset();

        if (state.panel == Browser::Panel::Bank || state.panel == Browser::Panel::CopyTo)
        {
            std::vector<ui::PresetEntry> banks;

            for (int b = 0; b < session::kPresetBanks; ++b)
                banks.push_back ({ Action::Bank, "BANK " + juce::String::charToString ((juce::juce_wchar) ('A' + b)), b });

            return banks;
        }

        if (state.panel == Browser::Panel::Sort)
        {
            std::vector<ui::PresetEntry> list;

            if (! pool)
            {
                list.push_back ({ Action::AddToPool, preset ? "ADD TO PRESET POOL" : "ADD TO POOL" });
                list.push_back ({ Action::SelectBank, "SELECT BANK" });
            }

            list.push_back ({ Action::Sort, state.alphabetic ? "SORT 123" : "SORT ABC" });

            if (preset)
                list.push_back ({ Action::Filter, "FILTER TAGS" });

            list.push_back ({ Action::Search, "SEARCH" });

            if (! pool)
                list.push_back ({ Action::ShowAll, juce::String ("SHOW ALL SLOTS  ") + (state.showAll ? "ON" : "OFF") });

            return list;
        }

        if (pool)
            return { { Action::Load, "LOAD TO TRACK" }, { Action::SaveHere, "SAVE TO HERE" }, { Action::Rename, "RENAME" },
                     { Action::Delete, "DELETE" }, { Action::SelectAll, "SELECT ALL" }, { Action::SelectUnused, "SELECT UNUSED" },
                     { Action::DeselectAll, "DESELECT ALL" } };

        if (preset)
            return { { Action::Load, "LOAD TO TRACK" }, { Action::CopyToBank, "COPY TO BANK" }, { Action::SaveHere, "SAVE TO HERE" },
                     { Action::Rename, "RENAME" }, { Action::EditTags, "EDIT TAGS" }, { Action::Delete, "DELETE" },
                     { Action::SelectAll, "SELECT ALL" }, { Action::DeselectAll, "DESELECT ALL" }, { Action::Protect, "TOGGLE PROTECT" } };

        return { { Action::Load, "LOAD TO PATTERN" }, { Action::CopyToBank, "COPY TO BANK" }, { Action::SaveHere, "SAVE TO HERE" },
                 { Action::LoadToEmpty, "LOAD TO EMPTY" }, { Action::Rename, "RENAME" }, { Action::Delete, "DELETE" },
                 { Action::SelectAll, "SELECT ALL" }, { Action::SelectUnused, "SELECT UNUSED" },
                 { Action::DeselectAll, "DESELECT ALL" }, { Action::Protect, "TOGGLE PROTECT" } };
    }

    void DecaTrackEditor::openPresetPanel (Browser::Panel panel)
    {
        auto& state = *presets;
        state.panel = state.panel == panel ? Browser::Panel::None : panel;
        state.panelIndex = 0;
        repaint();
    }

    // Les emplacements visés par une opération : les cochés, sinon la ligne choisie.
    std::vector<int> DecaTrackEditor::presetTargets() const
    {
        const auto& state = *presets;

        if (! state.marked.empty())
            return state.marked;

        const auto* row = state.current();
        return row != nullptr && ! row->empty ? std::vector<int> { row->slot } : std::vector<int> {};
    }

    void DecaTrackEditor::pressPresetEntry (int index)
    {
        auto& state = *presets;
        const auto entries = presetEntries();

        if (index < 0 || index >= (int) entries.size())
            return;

        const auto entry = entries[(std::size_t) index];
        const auto targets = presetTargets();
        const auto from = state.panel;
        state.panel = Browser::Panel::None;

        auto library = presetLibrary();
        const auto* row = state.current();
        const bool filled = row != nullptr && ! row->empty;
        const bool pool = state.mode == Browser::Mode::Pool;

        switch (entry.action)
        {
            case Action::Bank:
                if (from == Browser::Panel::CopyTo)
                {
                    int copied = 0;

                    for (const int slot : targets)
                        copied += library.copyToBank (state.kind, state.bank, slot, entry.bank) == session::LibraryStatus::Ok ? 1 : 0;

                    showMessage (count (copied, "copy") + " to bank " + juce::String::charToString ((juce::juce_wchar) ('A' + entry.bank))
                                 + (copied < (int) targets.size() ? "  (bank full)" : ""));
                    refreshPresets();
                }
                else
                    presetSetBank (entry.bank);

                break;

            case Action::SelectBank: state.panel = Browser::Panel::Bank; state.panelIndex = state.bank; break;
            case Action::CopyToBank:
                if (! targets.empty())
                {
                    state.panel = Browser::Panel::CopyTo;
                    state.panelIndex = 0;
                }
                break;

            case Action::Sort: state.alphabetic = ! state.alphabetic; refreshPresets(); preloadPreview(); break;
            case Action::Filter: state.panel = Browser::Panel::Filter; break;
            case Action::Search: state.panel = Browser::Panel::Search; break;
            case Action::ShowAll: state.showAll = ! state.showAll; refreshPresets(); preloadPreview(); break;

            case Action::AddToPool:
                if (! targets.empty())
                    addSelectionToPool (targets);
                break;

            case Action::Load:
                if (! filled)
                    break;

                if (state.isPreset())
                {
                    if (const auto preset = rowPreset (row->slot))
                        loadPreset (*preset);
                }
                else if (const auto kit = library.kit (state.bank, row->slot))
                    loadKit (*kit);

                preloadPreview();
                break;

            case Action::LoadToEmpty:
                if (filled)
                    if (const auto kit = library.kit (state.bank, row->slot))
                    {
                        endPreview();
                        int loaded = 0;

                        if (refuseContent (session::blockedTrack (project, *model::layoutDefaultPart (project.octatrack),
                                                                  session::kitContent (project, *kit)),
                                           "KIT NOT LOADED"))
                            break;

                        processor.editProject ("Kit to empty patterns",
                                               [&] (model::Project& p) { loaded = session::loadKitToEmptyPatterns (p, *kit); });
                        refreshProject();
                        showMessage (loaded > 0 ? "Loaded to " + count (loaded, "empty part") : juce::String ("No empty part"));
                    }
                break;

            case Action::SaveHere:
                if (row != nullptr)
                {
                    if (! pool)
                        presetSaveDialog (row->slot);
                    else
                        saveToPool (row->slot);
                }
                break;

            case Action::Rename:
                if (filled)
                {
                    state.target = row->slot;
                    state.saving = false;
                    state.name = utf8 (row->name);
                    state.panel = Browser::Panel::Name;
                }
                break;

            case Action::EditTags:
                if (! targets.empty())
                {
                    state.tags = 0;

                    for (const auto& r : state.rows)
                        if (r.slot == targets.front())
                            state.tags = r.tags;

                    state.panel = Browser::Panel::Tags;
                }
                break;

            case Action::Delete:
                if (! targets.empty())
                    presetConfirm ("Delete " + count ((int) targets.size(), state.isPreset() ? "preset" : "kit") + " ?",
                                   [this, targets] { deletePresets (targets); });
                break;

            case Action::Protect:
                for (const int slot : targets)
                {
                    bool locked = false;

                    for (const auto& r : state.rows)
                        if (r.slot == slot)
                            locked = r.locked;

                    reportLibrary (library.setProtected (state.kind, state.bank, slot, ! locked),
                                   locked ? "Protection removed" : "Protected");
                }

                refreshPresets();
                break;

            case Action::SelectAll:
            case Action::SelectUnused:
                state.marked.clear();

                for (const auto& r : state.rows)
                {
                    if (r.empty)
                        continue;

                    bool keep = entry.action == Action::SelectAll;

                    if (! keep && state.isPreset())
                    {
                        const auto preset = rowPreset (r.slot);
                        keep = preset && ! session::presetUsed (project, *preset);
                    }
                    else if (! keep)
                    {
                        const auto kit = library.kit (state.bank, r.slot);
                        keep = kit && ! session::kitUsed (project, *kit);
                    }

                    if (keep)
                        state.marked.push_back (r.slot);
                }

                break;

            case Action::DeselectAll: state.marked.clear(); break;
        }

        repaint();
    }

    // Clavier : flèches, Entrée, Échap, lettres (pads). Les touches F et Ctrl gardent leur rôle.
    bool DecaTrackEditor::handlePresetKey (const juce::KeyPress& key)
    {
        if (presets == nullptr || ! presets->open)
            return false;

        auto& state = *presets;
        const auto mods = key.getModifiers();
        const int code = key.getKeyCode();

        if (mods.isCommandDown() || mods.isCtrlDown() || mods.isAltDown()
            || (code >= juce::KeyPress::F1Key && code <= juce::KeyPress::F12Key))
            return false;

        const bool panel = state.panel == Browser::Panel::Sort || state.panel == Browser::Panel::Ops
                           || state.panel == Browser::Panel::Bank || state.panel == Browser::Panel::CopyTo;
        const bool list = state.panel == Browser::Panel::None || panel;

        if (code == juce::KeyPress::returnKey)
        {
            if (mods.isShiftDown())
                pressPresetPad (state.isPreset() ? 0 : selectedTrack, false);
            else
                presetActivate();
        }
        else if (code == juce::KeyPress::escapeKey)
        {
            if (mods.isShiftDown() && state.search.isNotEmpty())
            {
                state.search.clear();
                refreshPresets();
            }
            else
                presetBack();
        }
        else if (code == juce::KeyPress::upKey || code == juce::KeyPress::downKey)
        {
            const int delta = (code == juce::KeyPress::downKey ? 1 : -1) * (mods.isShiftDown() ? Browser::kRows : 1);

            if (panel)
            {
                const int size = (int) presetEntries().size();
                state.panelIndex = (state.panelIndex + (delta > 0 ? 1 : -1) + size) % juce::jmax (1, size);
                repaint();
            }
            else if (list)
                presetHighlight (state.cursor + delta);
        }
        else if (code == juce::KeyPress::leftKey && list)
            openPresetPanel (Browser::Panel::Sort);
        else if (code == juce::KeyPress::rightKey && list)
            openPresetPanel (Browser::Panel::Ops);
        else if (const auto pad = control::stepOfKey (code); pad && list)
        {
            if (heldKeys.press (*pad))
                pressPresetPad (*pad, mods.isShiftDown());

            repaint();
        }
        else if (code == 'L') // referme, comme la touche PRESET / KIT
            closePresets();

        return true;
    }
}
