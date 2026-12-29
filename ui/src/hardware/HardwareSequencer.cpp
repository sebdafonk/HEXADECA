#include "HardwareView.h"
#include "HardwareGeometry.h"
#include "OctaStyle.h"
#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "grid/GridStyle.h"

#include <decatrack/core/session/ControlMapping.h>
#include <decatrack/core/session/PatternEditing.h>
#include <decatrack/core/session/TrigEditing.h>

// Vue grille : la façade, avec à la place des pads le séquenceur (8 pistes, 16 pas). En CHROM, SLICE et SLOT, les
// cases de la piste choisie sont les 16 pads. Pour le reste (scènes, chaîne, BANK...), les pads reprennent la place.
namespace decatrack::ui
{
    using grid::font;
    using grid::mono;
    using grid::text;

    bool HardwareView::sequencer() const
    {
        const auto kind = pads();
        return ! editor.hardwarePanel && ! editor.presets->open
               && (kind == Pads::Steps || kind == Pads::Tracks || kind == Pads::Play);
    }

    std::optional<HardwareView::Hit> HardwareView::sequencerHit (juce::Point<float> p) const
    {
        for (int group = 0; group < kNumTrackGroups; ++group)
            if (hw::seqGroup (group).expanded (2.0f).contains (p))
                return Hit { Zone::SeqGroup, group };

        for (int column = 0; column < kNumSteps; ++column)
            if (hw::seqRuler (column).contains (p))
                return Hit { Zone::SeqRuler, column };

        const int track = trackAt (p);

        if (track < 0)
            return std::nullopt;

        for (const auto zone : { Zone::SeqTrack, Zone::SeqName, Zone::SeqMute, Zone::SeqSolo, Zone::SeqLevel })
            if (boundsOf ({ zone, track }).expanded (2.0f).contains (p))
                return Hit { zone, track };

        for (int column = 0; column < kNumSteps; ++column) // l'écart qui suit une case lui revient
            if (hw::seqStepBand (column).contains (p.x))
                return Hit { Zone::SeqStep, track * kNumSteps + column };

        return std::nullopt;
    }

    void HardwareView::pressSequencer (const Hit& hit, const juce::MouseEvent& e)
    {
        const bool shift = e.mods.isShiftDown();

        switch (hit.zone)
        {
            case Zone::SeqGroup: editor.trackGroup = hit.index; break;
            case Zone::SeqRuler:
                if (shift)
                    editor.pressStep (hit.index, true); // le pattern finit sur ce pas
                break;

            case Zone::SeqTrack: editor.pressTrack (hit.index, shift); break;
            case Zone::SeqName:  editor.pressTrack (hit.index, false); break;
            case Zone::SeqMute:  editor.pressTrack (hit.index, true); break;
            case Zone::SeqSolo:  editor.toggleSolo (hit.index); break;

            case Zone::SeqLevel:
                if (e.mods.isPopupMenu())
                {
                    editor.pressTrack (hit.index, false);
                    editor.showMidiMenu ({ ControlKind::Knob, boundsOf (hit), {}, {}, kKnobLevel });
                    break;
                }

                drag = Drag::Level;
                dragTrack = hit.index;
                dragStartValue = session::levelDbToKnob (editor.project.trackMix (hit.index).levelDb);
                dragStartY = toBase (e.position).y;
                ++mergeId;
                break;

            case Zone::SeqStep: pressCell (hit.index / kNumSteps, hit.index % kNumSteps, e); break;
            default: break;
        }
    }

    // Clic sur une case : pose ou enlève le trig ; en glissant, les cases suivantes de la même ligne prennent
    // le même état (une seule étape d'undo). Clic droit : le pas (p-locks, condition, micro-timing).
    void HardwareView::pressCell (int track, int column, const juce::MouseEvent& e)
    {
        if (pads() == Pads::Play) // la ligne choisie est jouée comme les pads ; une autre ligne se choisit sans jouer
        {
            if (track != editor.selectedTrack)
            {
                editor.pressTrack (track, false);
                return;
            }

            pressed = { Zone::Pad, column }; // au relâchement, la note finit
            pressPad (column, e);
            return;
        }

        if (track != editor.selectedTrack)
            editor.pressTrack (track, false);

        if (track != editor.selectedTrack) // Freeze tenu : la ligne choisit les pistes gelées
            return;

        if (e.mods.isShiftDown()) // le pattern finit sur ce pas
        {
            editor.pressStep (column, true);
            return;
        }

        if (e.mods.isPopupMenu()) // Maj : efface ses p-locks ; Ctrl : un pas de plus
        {
            editor.selectLockStep (column, false, e.mods.isCommandDown());
            return;
        }

        const int step = editor.stepPage * kNumSteps + column;

        if (step >= editor.pattern().trackLength (track))
            return;

        if (! editor.recOn()) // les cases ne posent rien sans REC
        {
            editor.showRecOff();
            return;
        }

        if (editor.stepMode == DecaTrackEditor::StepMode::Record) // trigs d'enregistrement (Maj + REC1)
        {
            editor.toggleRecordStep (step);
            return;
        }

        drag = Drag::Paint;
        paintValue = ! session::hasTrig (editor.project, editor.editRef(), track, step);
        ++mergeId;
        paintStep (column);
    }

    void HardwareView::drawSequencer (juce::Graphics& g) const
    {
        drawWell (g, hw::kPadWell);

        for (int group = 0; group < kNumTrackGroups; ++group)
        {
            KeyLook look;
            look.glow = group == editor.trackGroup ? 1.0f : 0.0f;
            const int first = group * kTracksPerGroup;
            auto name = "T" + juce::String (first + 1) + "-T" + juce::String (juce::jmin (kNumTracks, first + kTracksPerGroup));

            if (editor.project.octatrack) // les lots sont les deux familles de pistes
                name = model::isOctaMidiTrack (first) ? "MIDI 1-8" : "AUDIO 1-8";

            key (g, { Zone::SeqGroup, group }, name, look);
        }

        for (int column = 0; column < kNumSteps; ++column)
        {
            const auto r = hw::seqRuler (column);
            const int step = editor.stepPage * kNumSteps + column;
            text (g, juce::String (step + 1), r.withTrimmedRight (15.0f), font (10.0f, column % 4 == 0),
                  step >= editor.pattern().length ? colours::silk.withAlpha (0.35f) : (column % 4 == 0 ? colours::label : colours::silk));
            // La touche du clavier qui pose ce pas sur la piste choisie, ou joue son pad ; pâle : elle joue les pistes.
            text (g, juce::String::charToString ((juce::juce_wchar) control::kStepShortcutKeys[(size_t) column]),
                  r.withTrimmedLeft (22.0f), mono (10.0f, true), colours::accent.withAlpha (pads() == Pads::Tracks ? 0.45f : 1.0f));
        }

        for (int t = editor.firstShownTrack(); t < juce::jmin (kNumTracks, editor.firstShownTrack() + kTracksPerGroup); ++t)
            drawSequencerRow (g, t);
    }

    void HardwareView::drawSequencerRow (juce::Graphics& g, int track) const
    {
        const auto& mix = editor.project.trackMix (track);
        const bool current = track == editor.selectedTrack;
        bool soloed = false;

        for (int t = 0; t < kNumTracks; ++t)
            soloed = soloed || editor.project.trackMix (t).solo;

        const bool audible = ! mix.mute && (! soloed || mix.solo);

        KeyLook trackLook;
        trackLook.light = colours::accent;
        trackLook.glow = current ? 1.0f : 0.0f;
        trackLook.selected = editor.dropTrack == track;

        if (editor.delayControl()) // delay gelé : plein ; la piste a un delay : pâle
        {
            const bool frozen = (editor.freezeTracks >> track & 1u) != 0;
            trackLook.glow = frozen ? 1.0f : (editor.hasDelay (track) ? 0.4f : 0.0f);
        }

        key (g, { Zone::SeqTrack, track }, "T" + juce::String (track + 1), trackLook);

        if (editor.busActive[(size_t) track]) // sortie séparée activée par l'hôte
            drawLed (g, { boundsOf ({ Zone::SeqTrack, track }).getRight() - 6.0f, boundsOf ({ Zone::SeqTrack, track }).getY() + 6.0f },
                     2.2f, colours::accent, true);

        drawSequencerName (g, track, current, audible);

        KeyLook mute, solo;
        mute.light = colours::red;
        mute.glow = mix.mute ? 1.0f : 0.0f;
        solo.glow = mix.solo ? 1.0f : 0.0f;
        key (g, { Zone::SeqMute, track }, "M", mute);
        key (g, { Zone::SeqSolo, track }, "S", solo);

        drawMeter (g, hw::seqMeter (track % kTracksPerGroup), editor.meterLevels[(size_t) track], editor.clipHold[(size_t) track] > 0);
        drawKnobCap (g, boundsOf ({ Zone::SeqLevel, track }), session::levelDbToKnob (mix.levelDb));

        for (int column = 0; column < kNumSteps; ++column)
            drawSequencerCell (g, track, column);

        if (current && pads() == Pads::Play) // cette ligne est le jeu de pads
        {
            const int row = track % kTracksPerGroup;
            g.setColour (colours::accent);
            g.drawRoundedRectangle (hw::seqCell (row, 0).getUnion (hw::seqCell (row, kNumSteps - 1)).expanded (2.5f), 6.0f, 1.2f);
        }
    }

    // Le slot de la piste, à la manière de l'écran : la piste choisie en négatif.
    void HardwareView::drawSequencerName (juce::Graphics& g, int track, bool current, bool audible) const
    {
        const auto name = boundsOf ({ Zone::SeqName, track });
        const auto& sound = editor.sound (track);
        // Mode Octatrack : pistes MIDI en bleu, piste non conforme en rouge.
        const bool wrong = ! editor.project.allowsMachine (track, sound.machine);
        const bool midiTrack = editor.project.octatrack && model::isOctaMidiTrack (track);
        const auto colour = wrong ? octa::red : midiTrack ? octa::blue : colours::accent;
        g.setColour (current ? colour : grid::lcdBack);
        g.fillRoundedRectangle (name, 4.0f);
        g.setColour (colour.withAlpha (wrong || midiTrack ? 0.85f : 0.4f));
        g.drawRoundedRectangle (name, 4.0f, 1.0f);

        const auto ink = (current ? grid::lcdBack : colour).withAlpha (audible ? 1.0f : 0.4f);
        const bool streamed = sound.machine == model::MachineType::Static;
        const char* machines = "FSTNPM"; // ordre de MachineType
        juce::String label = "-";

        if (wrong)
            label = "NOT OK : " + juce::String (session::machineName (sound.machine));
        else if (midiTrack)
        {
            const int channel = juce::roundToInt (sound.param (model::ParamId::MidiChannel));
            label = "MIDI " + juce::String (track - model::kOctaAudioTracks + 1) + (channel >= 17 ? juce::String ("  CH OFF")
                        : "  CH " + juce::String (channel == 0 ? editor.project.trackMidiChannel (track) : channel));
        }
        else if (editor.project.isMaster (track))
            label = "MASTER";
        else if (sound.machine != model::MachineType::Flex && ! streamed)
        {
            const int channel = juce::roundToInt (sound.param (model::ParamId::MidiChannel));
            label = sound.machine == model::MachineType::Thru ? "THRU" : sound.machine == model::MachineType::Neighbor ? "NEIGHBOR"
                    : sound.machine == model::MachineType::Midi
                        ? (channel >= 17 ? juce::String ("MIDI OFF") : "MIDI CH " + juce::String (channel == 0 ? editor.project.trackMidiChannel (track) : channel))
                        : "PICKUP";
        }
        else if (isRecorderSlot (sound.sampleSlot))
            label = "R" + juce::String (sound.sampleSlot - kNumFlexSlots + 1);
        else if (model::isValidFlexSlot (sound.sampleSlot))
        {
            const auto& file = streamed ? editor.project.staticSample (sound.sampleSlot) : editor.project.flexSample (sound.sampleSlot);

            if (! file.empty())
                label = juce::String (sound.sampleSlot + 1).paddedLeft ('0', 3) + " "
                        + juce::File (juce::String::fromUTF8 (file.data(), (int) file.size())).getFileNameWithoutExtension();
        }

        const bool midiIn = editor.project.trackMidiInput (track) && ! model::isLiveMachine (sound.machine)
                            && ! model::isMidiMachine (sound.machine) && ! editor.project.isMaster (track);
        const float margin = midiIn ? 40.0f : midiTrack || wrong ? 0.0f : 12.0f; // lettre de la machine
        text (g, label, name.reduced (5.0f, 0.0f).withTrimmedRight (margin), mono (11.0f, midiTrack || wrong), ink,
              juce::Justification::centredLeft);

        if (midiIn) // ses trigs sont ignorés : les notes reçues la jouent
            text (g, "MIDI", name.reduced (5.0f, 0.0f).withTrimmedRight (12.0f), mono (9.0f, true), ink, juce::Justification::centredRight);

        if (! midiTrack && ! wrong) // le texte dit déjà la machine
            text (g, juce::String::charToString ((juce::juce_wchar) machines[(int) sound.machine]), name.reduced (5.0f, 0.0f),
                  mono (11.0f, true), ink, juce::Justification::centredRight);

        // État de la piste : elle sonne, recorder ou looper qui enregistre (rouge), overdub.
        if (const auto state = editor.trackStates[(size_t) track]; state != TrackState::Stopped)
        {
            g.setColour (state == TrackState::Recording ? colours::red
                         : state == TrackState::Overdubbing ? juce::Colours::white : (current ? grid::lcdBack : colours::accent));
            g.fillEllipse (name.getRight() - 22.0f, name.getCentreY() - 2.5f, 5.0f, 5.0f);
        }
    }
}
