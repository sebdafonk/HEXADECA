#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <decatrack/core/control/RecShortcuts.h>

// Notes MIDI de REC1..3, apprises par un clic droit sur la touche. Elles lancent, terminent ou vident le recorder
// (ou le looper d'un Pickup) de la piste choisie, sans toucher au pas sélectionné (contrairement au clic sur REC1,
// qui pose alors un trig d'enregistrement). Au clavier : V B N (EditorNoteRecord.cpp).
namespace decatrack
{
    namespace
    {
        constexpr const char* kNames[control::kNumRecTargets] = { "REC1", "REC2", "REC3" };
        const char* const kActions[control::kNumRecTargets] = { "record", "stop", "clear" };

        juce::String noteName (const control::MidiNote& n)
        {
            return "NOTE " + juce::String (n.number) + ", channel " + juce::String (n.channel);
        }
    }

    // Clic droit sur REC1..3 : apprendre une note MIDI.
    void DecaTrackEditor::showRecNoteMenu (int key, juce::Rectangle<float> screenBounds)
    {
        enum { kLearn = 1, kCancel, kForget };
        auto& midi = processor.getMidiRemote();

        juce::PopupMenu menu;
        menu.addSectionHeader (juce::String (kNames[key]) + " (" + juce::String (kActions[key]) + ")");

        if (midi.learningRec() == key)
            menu.addItem (kCancel, "Cancel MIDI learn");
        else
            menu.addItem (kLearn, "MIDI learn (play a note)");

        if (const auto assigned = midi.recNoteOf (key))
            menu.addItem (kForget, "Forget (" + noteName (*assigned) + ")");

        const auto area = localAreaToGlobal (ui::toWindow (screenBounds, scale).toNearestInt());
        juce::Component::SafePointer<DecaTrackEditor> safe (this);

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (area).withParentComponent (this),
                            [safe, key] (int item)
        {
            if (safe == nullptr || item == 0)
                return;

            auto& remote = safe->processor.getMidiRemote();

            if (item == kLearn)
            {
                remote.stopLearning();
                remote.startLearningRec (key);
            }
            else if (item == kCancel)
            {
                remote.stopLearningRec();
            }
            else
            {
                remote.forgetRec (key);
            }

            safe->repaint();
        });
    }

    juce::String DecaTrackEditor::recNotePrompt() const
    {
        const auto key = processor.getMidiRemote().learningRec();
        return key ? "LEARN " + juce::String (kNames[*key]) + " : PLAY A NOTE (ESC)" : juce::String();
    }

    // Piste choisie, donnée aux notes MIDI (elles agissent aussi fenêtre fermée) ; note apprise.
    void DecaTrackEditor::refreshRecShortcuts()
    {
        processor.publishRecTrack (selectedTrack, sound (selectedTrack).machine == model::MachineType::Pickup);

        if (const auto key = processor.getMidiRemote().takeLearnedRec())
            if (const auto note = processor.getMidiRemote().recNoteOf (*key))
                showMessage (noteName (*note) + " > " + kNames[*key]);
    }
}
