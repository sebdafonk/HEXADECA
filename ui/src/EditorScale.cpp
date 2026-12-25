#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <decatrack/core/midi/MidiSettings.h>

// Gamme de la piste (SCAL / ROOT de la part, communs avec l'arpégiateur de la machine MIDI) : pads CHROM
// repliés sur la gamme et clavier MIDI ramené à la gamme. Se règle au clic droit sur CHROM.
namespace decatrack
{
    namespace
    {
        constexpr const char* kRoots[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        constexpr int kScaleFirst = 1, kRootFirst = 100; // entrées du menu
    }

    int DecaTrackEditor::trackScale() const
    {
        return juce::jlimit (0, model::kNumArpScales - 1, juce::roundToInt (sound (selectedTrack).param (model::ParamId::ArpScale)));
    }

    int DecaTrackEditor::trackRoot() const
    {
        return juce::jlimit (0, 11, juce::roundToInt (sound (selectedTrack).param (model::ParamId::ArpRoot)));
    }

    int DecaTrackEditor::chromSemitones (int key) const
    {
        return octave * 12 + midi::foldedSemitones (key, trackScale(), trackRoot());
    }

    juce::String DecaTrackEditor::scaleName() const
    {
        return trackScale() > 0 ? juce::String (kRoots[trackRoot()]) + " " + midi::arpScaleName (trackScale()) : juce::String();
    }

    void DecaTrackEditor::showScaleMenu (juce::Rectangle<float> boxBounds)
    {
        const int track = selectedTrack;

        juce::PopupMenu menu;
        menu.addSectionHeader ("T" + juce::String (track + 1) + " scale : CHROM pads and MIDI keyboard");

        for (int scale = 0; scale < model::kNumArpScales; ++scale)
            menu.addItem (kScaleFirst + scale, midi::arpScaleName (scale), true, scale == trackScale());

        juce::PopupMenu roots;

        for (int root = 0; root < 12; ++root)
            roots.addItem (kRootFirst + root, kRoots[root], true, root == trackRoot());

        menu.addSeparator();
        menu.addSubMenu ("Root : " + juce::String (kRoots[trackRoot()]), roots);

        const auto area = localAreaToGlobal (ui::toWindow (boxBounds, scale).toNearestInt());
        juce::Component::SafePointer<DecaTrackEditor> safe (this);

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (area).withParentComponent (this),
                            [safe, track] (int item)
        {
            if (safe == nullptr || item == 0)
                return;

            const bool isRoot = item >= kRootFirst;
            const auto id = isRoot ? model::ParamId::ArpRoot : model::ParamId::ArpScale;
            const auto value = static_cast<float> (isRoot ? item - kRootFirst : item - kScaleFirst);
            const auto ref = safe->editRef();

            safe->releasePlayedKey();
            safe->processor.editProject ("Scale T" + std::to_string (track + 1), [&] (model::Project& p)
            {
                p.editPart (ref.bank, p.pattern (ref.bank, ref.pattern).partIndex).track (track).setParam (id, value);
            });
            safe->refreshProject();
            safe->showMessage ("T" + juce::String (track + 1) + " SCALE "
                               + (safe->scaleName().isNotEmpty() ? safe->scaleName() : juce::String ("OFF")));
        });
    }
}
