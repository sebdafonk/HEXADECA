#include "PluginEditor.h"
#include "PluginProcessor.h"

// Clavier MIDI : le moteur joue ses notes comme les pads affichés (CHROM, SLICE, SLOT ; CHROM dans les
// autres modes). L'interface lui dit où elle en est et, pas sélectionné, verrouille ce qui vient de sonner.
namespace decatrack
{
    namespace
    {
        enum { kOff = 1, kTrackChannels, kAutoOff, kAutoFirst = 10 };
    }

    void DecaTrackEditor::publishKeyboard()
    {
        render::KeyboardSetup setup;
        setup.channel = processor.keyboardChannel();
        setup.autoChannel = processor.autoChannel();
        setup.track = selectedTrack;
        setup.action = stepMode == StepMode::Slice      ? render::KeyboardAction::Slice
                       : stepMode == StepMode::SlotPads ? render::KeyboardAction::Slot
                                                        : render::KeyboardAction::Chrom;
        setup.slot = lockStep >= 0 ? juce::jmax (0, currentSlot() + 1) : 0; // le sample verrouillé sur le pas
        processor.getEngine().setKeyboard (setup);
        const bool pads = stepMode == StepMode::Chrom || stepMode == StepMode::Slice || stepMode == StepMode::SlotPads;
        processor.getEngine().setRecordTrack (noteRecord && ! presets->open ? selectedTrack : -1,
                                              pads ? std::optional (setup.action) : std::nullopt);
    }

    void DecaTrackEditor::takeKeyboardNotes()
    {
        for (render::KeyboardNote note; processor.getEngine().popKeyboardNote (note);)
        {
            const auto mode = note.action == render::KeyboardAction::Chrom ? StepMode::Chrom
                              : note.action == render::KeyboardAction::Slice ? StepMode::Slice
                                                                             : StepMode::SlotPads;

            // Comme un clic sur le pad : seulement avec ses pads à l'écran.
            if (note.track == selectedTrack && lockStep >= 0 && recOn() && stepMode == mode)
            {
                lockPadOnSteps (mode, note.value);
                refreshSample();
                continue;
            }

            const auto track = "T" + juce::String (note.track + 1) + " ";

            if (mode == StepMode::Chrom)
                showMessage (track + (note.value > 0 ? "+" : "") + juce::String (note.value) + " semitones");
            else if (mode == StepMode::Slice)
                showMessage (track + "SLICE " + juce::String (note.value));
            else
                showMessage (track + "SLOT " + juce::String (note.value + 1).paddedLeft ('0', 3));
        }
    }

    void DecaTrackEditor::showKeyboardMenu (juce::Rectangle<float> boxBounds)
    {
        const int current = processor.keyboardChannel();
        const int autoChannel = processor.autoChannel();

        juce::PopupMenu menu;
        menu.addSectionHeader ("MIDI keyboard plays CHROM, SLICE, SLOT");
        menu.addItem (kOff, "Off", true, current == render::KeyboardSetup::kOff);
        menu.addItem (kTrackChannels, "Each track on its own channel (CH in the mixer)", true,
                      current == render::KeyboardSetup::kTrackChannels);

        menu.addSeparator();
        juce::PopupMenu channels;
        channels.addItem (kAutoOff, "Off", true, autoChannel == render::KeyboardSetup::kOff);

        for (int channel = 1; channel <= kNumMidiChannels; ++channel)
            channels.addItem (kAutoFirst + channel, "Channel " + juce::String (channel), true, autoChannel == channel);

        menu.addSubMenu ("AUTO CHANNEL (plays the selected track)", channels, true, nullptr,
                         autoChannel != render::KeyboardSetup::kOff);

        const auto area = localAreaToGlobal (ui::toWindow (boxBounds, scale).toNearestInt());
        juce::Component::SafePointer<DecaTrackEditor> safe (this);

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (area).withParentComponent (this),
                            [safe] (int item)
        {
            if (safe == nullptr || item == 0)
                return;

            if (item >= kAutoFirst || item == kAutoOff)
            {
                const int channel = item == kAutoOff ? render::KeyboardSetup::kOff : item - kAutoFirst;
                safe->processor.setAutoChannel (channel);
                safe->showMessage (channel == render::KeyboardSetup::kOff ? juce::String ("AUTO CHANNEL OFF")
                                                                          : "AUTO CHANNEL " + juce::String (channel));
            }
            else
            {
                const int channel = item == kTrackChannels ? render::KeyboardSetup::kTrackChannels
                                                           : render::KeyboardSetup::kOff;
                safe->processor.setKeyboardChannel (channel);
                safe->showMessage (channel == render::KeyboardSetup::kOff ? "KEYBOARD OFF" : "KEYBOARD: TRACK CHANNELS");
            }

            safe->publishKeyboard();
        });
    }
}
