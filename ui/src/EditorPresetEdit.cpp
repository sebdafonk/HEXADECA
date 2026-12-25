#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <decatrack/core/session/PresetTransfer.h>

#include <algorithm>

// Presets et kits : réserve, renommage, effacement et étiquettes.
namespace decatrack
{
    namespace
    {
        using Browser = ui::PresetBrowser;

        juce::String utf8 (const std::string& text) { return juce::String::fromUTF8 (text.data(), (int) text.size()); }

        juce::String count (int n, const char* what) { return juce::String (n) + " " + what + (n > 1 ? "s" : ""); }
    }

    void DecaTrackEditor::addSelectionToPool (const std::vector<int>& slots)
    {
        const auto& state = *presets;
        const auto library = presetLibrary();
        int added = 0;
        bool midi = false, full = false;
        endPreview();

        processor.editProject ("Add to preset pool", [&] (model::Project& p)
        {
            for (const int slot : slots)
            {
                if (! state.isPreset())
                {
                    if (const auto kit = library.kit (state.bank, slot))
                        added += session::addKitToPool (p, *kit);
                }
                else if (const auto preset = library.preset (state.bank, slot))
                {
                    const auto result = session::addToPool (p, *preset);
                    added += result == session::PoolResult::Added ? 1 : 0;
                    midi = midi || result == session::PoolResult::MidiRefused;
                    full = full || result == session::PoolResult::Full;
                }
            }
        });
        refreshProject();
        preloadPreview();
        showMessage (count (added, "preset") + " added to the pool" + (full ? "  (pool full)" : midi ? "  (MIDI presets refused)" : ""));
    }

    void DecaTrackEditor::saveToPool (int index)
    {
        auto preset = session::presetFromTrack (project, editRef(), selectedTrack);

        if (model::isMidiMachine (preset.sound.machine))
        {
            showMessage ("MIDI presets cannot go to the pool");
            return;
        }

        preset.name = session::suggestedPresetName (project, editRef(), selectedTrack);
        endPreview();
        processor.editProject ("Save to preset pool", [&] (model::Project& p)
        {
            if (index >= 0 && index < (int) p.pool->size())
                p.pool.edit()[(std::size_t) index] = preset;
        });
        refreshProject();
        refreshPresets();
        preloadPreview();
        showMessage ("Saved to the pool : " + utf8 (preset.name));
    }

    void DecaTrackEditor::renamePreset (int slot, const std::string& name)
    {
        if (presets->mode == Browser::Mode::Pool)
        {
            endPreview();
            processor.editProject ("Rename pool preset", [&] (model::Project& p)
            {
                if (slot >= 0 && slot < (int) p.pool->size())
                    p.pool.edit()[(std::size_t) slot].name = name;
            });
            refreshProject();
        }
        else
            reportLibrary (presetLibrary().rename (presets->kind, presets->bank, slot, name), "Renamed " + utf8 (name));

        refreshPresets();
        preloadPreview();
    }

    void DecaTrackEditor::deletePresets (const std::vector<int>& slots)
    {
        auto& state = *presets;
        endPreview();
        int removed = 0, kept = 0;

        if (state.mode == Browser::Mode::Pool)
        {
            auto sorted = slots;
            std::sort (sorted.rbegin(), sorted.rend());
            processor.editProject ("Delete pool presets", [&] (model::Project& p)
            {
                for (const int i : sorted)
                    if (i >= 0 && i < (int) p.pool->size())
                    {
                        p.pool.edit().erase (p.pool.edit().begin() + i);
                        ++removed;
                    }
            });
            refreshProject();
        }
        else
        {
            auto library = presetLibrary();

            for (const int slot : slots)
                (library.remove (state.kind, state.bank, slot) == session::LibraryStatus::Ok ? removed : kept) += 1;
        }

        state.marked.clear();
        refreshPresets();
        preloadPreview();
        showMessage (juce::String (removed) + " deleted" + (kept > 0 ? "  (" + juce::String (kept) + " protected)" : juce::String()));
    }

    void DecaTrackEditor::applyPresetTags()
    {
        auto& state = *presets;
        auto library = presetLibrary();
        int refused = 0;

        for (const int slot : presetTargets())
            refused += library.setTags (state.bank, slot, state.tags) == session::LibraryStatus::Ok ? 0 : 1;

        state.panel = Browser::Panel::None;
        refreshPresets();
        preloadPreview();
        showMessage (refused > 0 ? "Protected slot" : "Tags saved");
    }

    void DecaTrackEditor::presetToggleTag (int tag)
    {
        auto& state = *presets;
        const auto bit = std::uint32_t { 1 } << tag;

        if (state.panel == Browser::Panel::Filter)
        {
            state.filter ^= bit;
            refreshPresets();
            preloadPreview();
        }
        else
            state.tags ^= bit;

        repaint();
    }
}
