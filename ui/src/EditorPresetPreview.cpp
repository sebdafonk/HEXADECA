#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <decatrack/core/session/PresetTransfer.h>

#include <algorithm>

// Presets et kits : pré-écoute par les pads, et la ligne d'état sous l'écran.
namespace decatrack
{
    namespace
    {
        using Browser = ui::PresetBrowser;

        juce::String utf8 (const std::string& text) { return juce::String::fromUTF8 (text.data(), (int) text.size()); }
    }

    // ---- Pré-écoute -------------------------------------------------------------------------------

    // Le projet tel qu'il serait avec la ligne choisie ; withSound faux : seuls ses samples sont placés
    // (chargés d'avance), le son ne change pas.
    std::optional<model::Project> DecaTrackEditor::previewProject (bool withSound)
    {
        auto& state = *presets;
        const auto* row = state.current();

        if (row == nullptr || row->empty)
            return std::nullopt;

        auto other = project;
        const auto ref = editRef();
        const int part = pattern().partIndex;
        const auto before = other.part (ref.bank, part);

        if (state.isPreset())
        {
            const auto preset = rowPreset (row->slot);

            if (! preset)
                return std::nullopt;

            session::applyPreset (other, ref, selectedTrack, *preset);
        }
        else
        {
            const auto kit = presetLibrary().kit (state.bank, row->slot);

            if (! kit)
                return std::nullopt;

            session::applyKit (other, ref.bank, part, *kit);
        }

        if (! withSound)
            other.editPart (ref.bank, part) = before;

        return other;
    }

    void DecaTrackEditor::preloadPreview()
    {
        auto& state = *presets;
        endPreview();

        if (! state.open || state.mode == Browser::Mode::Save)
            return;

        if (const auto other = previewProject (false))
        {
            processor.getEngine().audition (*other);
            state.loaded = state.cursor;
        }
    }

    void DecaTrackEditor::endPreview()
    {
        processor.getEngine().endAudition();

        if (presets != nullptr)
            presets->loaded = -1;
    }

    // Pad ou lettre : la ligne choisie jouée sur la piste (kit : le pad n joue la piste n). Maj : choisit
    // la piste, sans jouer.
    void DecaTrackEditor::pressPresetPad (int pad, bool shift)
    {
        releasePlayedKey();

        if (shift)
        {
            if (pad < kNumTracks)
            {
                pressTrack (pad, false);
                refreshProject();
                preloadPreview();
            }

            return;
        }

        const bool kit = ! presets->isPreset();

        if (kit && pad >= kNumTracks)
            return;

        const auto other = previewProject (true);

        if (! other)
            return;

        const int track = kit ? pad : selectedTrack;
        const auto ref = editRef();
        const auto& s = other->part (ref.bank, pattern().partIndex).track (track);

        if (model::isLiveMachine (s.machine) || model::isMidiMachine (s.machine) || project.isMaster (track))
        {
            showMessage ("No preview for this machine");
            return;
        }

        processor.getEngine().audition (*other);
        const bool streamed = s.machine == model::MachineType::Static;
        const auto kind = streamed ? sample::SlotKind::Static : sample::SlotKind::Flex;

        if (! (! streamed && isRecorderSlot (s.sampleSlot))
            && (! model::isValidFlexSlot (s.sampleSlot)
                || processor.getEngine().sampleState (kind, s.sampleSlot) != sample::SlotState::Ready))
        {
            showMessage ("Sample loading...");
            return;
        }

        playedKey = pad;
        playedTrack = track;
        const int semitones = ! kit && stepMode == StepMode::Chrom ? chromSemitones (pad) : 0;
        processor.getEngine().playNote (track, semitones, 0, 0, render::KeyboardAction::Chrom);
    }

    juce::String DecaTrackEditor::presetPrompt() const
    {
        const auto& state = *presets;
        const auto track = "T" + juce::String (selectedTrack + 1);

        if (state.panel == Browser::Panel::Name)
            return "Type the name, Enter: " + juce::String (state.saving ? "save" : "rename") + ", Esc: cancel";

        if (state.panel == Browser::Panel::Confirm)
            return "Enter or YES: confirm  -  Esc or NO: cancel";

        switch (state.mode)
        {
            case Browser::Mode::Load:
                return state.isPreset() ? "LOAD PRESET : pads preview the highlighted preset on " + track
                                        : juce::String ("LOAD KIT : pads preview the tracks of the highlighted kit");
            case Browser::Mode::Save:
                return state.isPreset() ? "SAVE PRESET " + track + " : pick a slot" : juce::String ("SAVE KIT : pick a slot");
            case Browser::Mode::Manage:
                return state.isPreset() ? "MANAGE PRESETS : operations on the selection or the highlighted preset"
                                        : "MANAGE KITS : operations on the selection or the highlighted kit";
            case Browser::Mode::Pool: break;
        }

        return "PRESET POOL : " + juce::String ((int) project.pool->size()) + " / " + juce::String (model::kMaxPoolPresets)
               + " presets saved with the project";
    }
}
