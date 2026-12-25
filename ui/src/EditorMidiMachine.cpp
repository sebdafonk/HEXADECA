#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <decatrack/core/midi/MidiSettings.h>
#include <decatrack/core/session/ControlMapping.h>

// Machine MIDI : ce que montrent les fenêtres NOTE, ARP, ARP SETUP et CTRL, et la séquence de l'arpégiateur
// (pas actifs et décalages), réglée à la souris sur ARP SETUP (comme la forme dessinée du LFO).
namespace decatrack
{
    void DecaTrackEditor::fillMidiScreen (ui::ScreenInfo& info) const
    {
        const auto& s = sound (selectedTrack);

        if (! model::isMidiMachine (s.machine))
            return;

        info.midi = true;
        info.fileName.clear();
        info.sampleState.clear();
        info.overview.clear();
        const auto value = [this] (model::ParamId id) { return paramValue (id, session::kSrcPage); };

        const int root = juce::jlimit (0, 127, juce::roundToInt (value (model::ParamId::MidiNote)));
        info.chord.push_back (root);

        for (int i = 0; i < 3; ++i)
        {
            const int offset = juce::roundToInt (value (static_cast<model::ParamId> (static_cast<int> (model::ParamId::MidiNote2) + i)));

            if (offset != 0)
                info.chord.push_back (juce::jlimit (0, 127, root + offset));
        }

        const int channel = juce::roundToInt (s.param (model::ParamId::MidiChannel));
        info.midiChannel = channel == 0 ? "CH " + juce::String (project.trackMidiChannel (selectedTrack))
                                        : (channel >= 17 ? juce::String ("OFF") : "CH " + juce::String (channel));
        info.slotText = "MIDI " + info.midiChannel;

        for (int i = 0; i < model::kNumArpSteps; ++i)
            info.arpOffsets[(size_t) i] = juce::roundToInt (s.param (model::arpStepParam (i)));

        info.arpMask = (unsigned) juce::roundToInt (s.param (model::ParamId::ArpMask));
        info.arpLength = juce::roundToInt (s.param (model::ParamId::ArpLength));
        const auto mode = juce::roundToInt (value (model::ParamId::ArpMode));
        info.arpText = juce::String (midi::arpModeName (mode)) + "   SPD " + juce::String (juce::roundToInt (value (model::ParamId::ArpSpeed)))
                       + "   " + juce::String (juce::roundToInt (value (model::ParamId::ArpRange))) + "OCT";
        info.scaleText = juce::String (midi::arpScaleName (juce::roundToInt (s.param (model::ParamId::ArpScale))))
                         + " " + juce::String (session::formatParam (model::ParamId::ArpRoot, s.param (model::ParamId::ArpRoot)));
    }

    // Décalage (demi-tons) d'un pas de la séquence : toujours le réglage de la part, un glisser = une étape d'undo.
    void DecaTrackEditor::setArpOffset (int step, int semitones)
    {
        if (step < 0 || step >= model::kNumArpSteps)
            return;

        const auto id = model::arpStepParam (step);
        const float value = (float) juce::jlimit (-24, 24, semitones);
        const int track = selectedTrack;

        if (sound (track).param (id) == value)
            return;

        processor.editProject ("Arp step T" + std::to_string (track + 1), [&] (model::Project& p)
        {
            const auto ref = editRef();
            p.editPart (ref.bank, p.pattern (ref.bank, ref.pattern).partIndex).track (track).setParam (id, value);
        }, gestureId);
        refreshProject();
    }

    void DecaTrackEditor::toggleArpStep (int step)
    {
        if (step < 0 || step >= model::kNumArpSteps)
            return;

        const int track = selectedTrack;
        const auto mask = (unsigned) juce::roundToInt (sound (track).param (model::ParamId::ArpMask)) ^ (1u << step);

        processor.editProject ("Arp step T" + std::to_string (track + 1), [&] (model::Project& p)
        {
            const auto ref = editRef();
            p.editPart (ref.bank, p.pattern (ref.bank, ref.pattern).partIndex).track (track).setParam (model::ParamId::ArpMask, (float) mask);
        });
        refreshProject();
    }
}
