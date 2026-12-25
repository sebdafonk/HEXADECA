#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <decatrack/core/session/PresetTransfer.h>

#include <algorithm>

// Presets et kits : enregistrement (fenêtre du nom et des étiquettes).
namespace decatrack
{
    namespace
    {
        using Browser = ui::PresetBrowser;

        juce::String utf8 (const std::string& text) { return juce::String::fromUTF8 (text.data(), (int) text.size()); }
    }

    // ---- Enregistrement -------------------------------------------------------------------------

    void DecaTrackEditor::presetSaveDialog (int slot)
    {
        auto& state = *presets;
        const auto library = presetLibrary();
        const auto ref = editRef();
        state.target = slot;
        state.saving = true;
        state.tags = 0;

        if (state.isPreset())
        {
            const auto before = library.preset (state.bank, slot);

            if (before && before->locked)
            {
                showMessage ("Protected slot");
                return;
            }

            state.name = utf8 (session::suggestedPresetName (project, ref, selectedTrack));
            state.tags = session::presetFromTrack (project, ref, selectedTrack).tags;
        }
        else
        {
            const auto before = library.kit (state.bank, slot);

            if (before && before->locked)
            {
                showMessage ("Protected slot");
                return;
            }

            const auto title = project.name.empty() ? juce::String ("KIT") : utf8 (project.name).toUpperCase();
            state.name = before ? utf8 (before->name) : (title + " " + juce::String (pattern().partIndex + 1));
        }

        state.name = state.name.substring (0, model::kMaxPresetNameLength);
        state.panel = Browser::Panel::Name;
        repaint();
    }

    // Nom validé : enregistrer (après confirmation si l'emplacement est pris) ou renommer.
    void DecaTrackEditor::presetNameEntered()
    {
        auto& state = *presets;
        const auto name = state.name.trim().substring (0, model::kMaxPresetNameLength).toStdString();

        if (name.empty())
        {
            showMessage ("Type a name");
            return;
        }

        state.panel = Browser::Panel::None;

        if (! state.saving)
        {
            renamePreset (state.target, name);
            return;
        }

        const auto write = [this, name]
        {
            auto& s = *presets;
            auto library = presetLibrary();
            session::LibraryStatus status;

            if (s.isPreset())
            {
                auto preset = session::presetFromTrack (project, editRef(), selectedTrack);
                preset.name = name;
                preset.tags = s.tags | preset.tags; // MIDI reste mise à une machine MIDI
                status = library.savePreset (s.bank, s.target, preset);
            }
            else
            {
                auto kit = session::kitFromPart (project, editRef().bank, pattern().partIndex);
                kit.name = name;
                status = library.saveKit (s.bank, s.target, kit);
            }

            const auto where = juce::String::charToString ((juce::juce_wchar) ('A' + s.bank)) + " "
                               + juce::String (s.target + 1).paddedLeft ('0', 3);
            reportLibrary (status, "Saved " + where + "  " + utf8 (name));
            const int saved = s.target;
            const bool closes = s.mode == Browser::Mode::Save;

            if (closes && status != session::LibraryStatus::WriteFailed)
            {
                closePresets();
                return;
            }

            s.loaded = -1;
            refreshPresets();

            for (int i = 0; i < (int) s.rows.size(); ++i)
                if (s.rows[(std::size_t) i].slot == saved)
                    presetHighlight (i);
        };

        if (presetLibrary().occupied (state.kind, state.bank, state.target))
            presetConfirm ("Overwrite slot " + juce::String (state.target + 1).paddedLeft ('0', 3) + " ?", write);
        else
            write();

        repaint();
    }

    void DecaTrackEditor::reportLibrary (session::LibraryStatus status, const juce::String& done)
    {
        using Status = session::LibraryStatus;

        showMessage (status == Status::Ok                ? done
                     : status == Status::SampleNotCopied ? done + "  (sample file not copied)"
                     : status == Status::Protected       ? juce::String ("Protected slot")
                     : status == Status::Empty           ? juce::String ("Empty slot")
                     : status == Status::BankFull        ? juce::String ("Bank full")
                                                         : "Cannot write to " + processor.getSettings().presetLibrary().getFullPathName());
    }
}
