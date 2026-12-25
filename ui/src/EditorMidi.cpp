#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "MidiExportKey.h"
#include "hardware/HardwareView.h"

#include <decatrack/core/session/ProjectSession.h>

#include <utility>

// MIDI learn : menu (clic droit sur un encodeur ou le crossfader) et valeurs reçues pour les
// encodeurs, appliquées comme à la souris (part, p-lock, scène, éditeur de slices). Le crossfader est
// piloté par le processor : il bouge même fenêtre fermée. Et la touche MIDI d'export (module 2.13).
namespace decatrack
{
    namespace
    {
        static_assert (ui::kKnobMaster == 0 && ui::kKnobLevel == 1 && ui::kKnobFirstParam == 2
                           && ui::kNumParams + ui::kKnobFirstParam == control::kNumKnobTargets,
                       "les cibles MIDI des encodeurs suivent l'ordre des encodeurs de la facade");

        constexpr std::uint32_t kGestureGapMs = 1000; // silence qui termine un geste (une étape d'undo)

        enum MenuItem { kLearn = 1, kCancel, kForget };

        juce::String targetName (int target)
        {
            if (target == control::kCrossfaderTarget) return "CROSSFADER";

            const int knob = target - control::knobTarget (0);

            if (knob == ui::kKnobMaster) return "MASTER";
            if (knob == ui::kKnobLevel)  return "LEVEL";

            return "ENCODER " + juce::String::charToString ((juce::juce_wchar) ('A' + knob - ui::kKnobFirstParam));
        }

        juce::String controlName (const control::MidiControl& c)
        {
            return "CC " + juce::String (c.number) + ", channel " + juce::String (c.channel);
        }
    }

    void DecaTrackEditor::showMidiMenu (const ui::Control& c)
    {
        const int target = c.kind == ui::ControlKind::Fader ? control::kCrossfaderTarget : control::knobTarget (c.index);
        auto& midi = processor.getMidiRemote();

        juce::PopupMenu menu;
        menu.addSectionHeader (targetName (target));

        if (midi.learningTarget() == target)
            menu.addItem (kCancel, "Cancel MIDI learn");
        else
            menu.addItem (kLearn, "MIDI learn");

        if (const auto assigned = midi.controlOf (target))
            menu.addItem (kForget, "Forget (" + controlName (*assigned) + ")");

        const auto area = localAreaToGlobal (ui::toWindow (c.bounds, scale).toNearestInt());
        juce::Component::SafePointer<DecaTrackEditor> safe (this);

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (area).withParentComponent (this),
                            [safe, target] (int item)
        {
            if (safe == nullptr || item == 0)
                return;

            auto& remote = safe->processor.getMidiRemote();

            if (item == kLearn)
                remote.startLearning (target);
            else if (item == kCancel)
                remote.stopLearning();
            else
                remote.forget (target);

            safe->repaint();
        });
    }

    juce::String DecaTrackEditor::midiPrompt() const
    {
        if (const auto rec = recNotePrompt(); rec.isNotEmpty())
            return rec;

        const auto target = processor.getMidiRemote().learningTarget();
        return target ? "LEARN " + targetName (*target) + " : MOVE A CC (ESC)" : juce::String();
    }

    bool DecaTrackEditor::cancelMidiLearn()
    {
        auto& midi = processor.getMidiRemote();

        if (midi.learningRec())
        {
            midi.stopLearningRec();
            return true;
        }

        if (! midi.learningTarget())
            return false;

        midi.stopLearning();
        return true;
    }

    void DecaTrackEditor::refreshMidi()
    {
        auto& midi = processor.getMidiRemote();

        if (const auto target = midi.takeLearned())
            if (const auto assigned = midi.controlOf (*target))
                showMessage (controlName (*assigned).toUpperCase() + " > " + targetName (*target));

        // Une étape d'undo par geste : nouveau geste après un silence, ou si l'encodeur vise autre chose.
        const auto context = (std::uint64_t) selectedTrack | ((std::uint64_t) page << 8) | ((std::uint64_t) (lockStep + 1) << 16)
                             | ((std::uint64_t) shownPattern << 32) | ((std::uint64_t) (inSceneMode() ? 1 + sceneSide : 0) << 48)
                             | ((std::uint64_t) (sliceEditor ? 1 + sliceSelected : 0) << 56);
        const auto now = juce::Time::getMillisecondCounter();

        for (int knob = 0; knob < control::kNumKnobTargets; ++knob)
        {
            const auto value = midi.takeKnob (knob);

            if (! value)
                continue;

            auto& gesture = midiGestures[(size_t) knob];

            if (gesture.mergeId == 0 || gesture.context != context || now - gesture.time > kGestureGapMs)
                gesture.mergeId = nextGestureId++;

            gesture.context = context;
            gesture.time = now;
            setKnobValue (knob, *value, gesture.mergeId);
            repaint();
        }
    }

    // ---- Touche MIDI (module 2.13) -----------------------------------------------------------------

    void DecaTrackEditor::addMidiExportKey()
    {
                        const ui::Control control { ui::ControlKind::Key, ui::HardwareView::midiKeyBounds(), "MIDI", "Export",
                                    ui::kKeyMidiExport, ui::Icon::None, true };
        midiExport = std::make_unique<MidiExportKey> (control, [this]
                {
                    const auto name = session::utf8FromPath (processor.getEngine().projectFile().stem());
                    return MidiExportKey::Source { project, shownPattern, selectedTrack, false /* Maj : lu par la touche */, fillActive(),
                                                   shownCrossfader, name };
                },
                [this] (const juce::String& text)
                {
                    showMessage (text);
                    repaint();
                });

        addAndMakeVisible (*midiExport);
        midiExport->place (scale);
    }
}
