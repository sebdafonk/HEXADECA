#include "HardwareView.h"
#include "HardwareGeometry.h"
#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <decatrack/core/session/ControlMapping.h>
#include <decatrack/core/session/FxMapping.h>
#include <decatrack/core/session/PatternEditing.h>

// Façade matérielle : appuis sur les touches et les pads. Les gestes sont ceux de la grille ; tout passe
// par l'éditeur. Encodeurs, écran, glisser et double-clic : HardwareGestures.cpp.
namespace decatrack::ui
{
    namespace
    {
        constexpr live::LooperCommand kRecCommands[] = { live::LooperCommand::Record, live::LooperCommand::Stop,
                                                         live::LooperCommand::Clear };
    }

    void HardwareView::mouseMove (const juce::MouseEvent& e)
    {
        const auto next = hintFor (hitAt (toBase (e.position)));

        if (next != hint)
        {
            hint = next;
            repaint();
        }
    }

    void HardwareView::mouseExit (const juce::MouseEvent&)
    {
        hint.clear();
        repaint();
    }

    void HardwareView::mouseDown (const juce::MouseEvent& e)
    {
        editor.grabKeyboardFocus();

        if (menu != Menu::None) // le menu ouvert prend les clics
        {
            pressed = {};
            pressMenu (toBase (e.position));
            editor.repaint();
            return;
        }

        pressed = hitAt (toBase (e.position));

        if (pressed.zone >= Zone::PresetBank)
            pressPreset (pressed, e);
        else if (pressed.zone == Zone::Pad && editor.presets->open)
            editor.pressPresetPad (pressed.index, e.mods.isShiftDown()); // pré-écoute, jamais un pas
        else
            press (pressed, e);

        syncDeck();
        syncPresets();

        if (presetEntry.isVisible()) // un clic sur une étiquette ne coupe pas la frappe du nom
            presetEntry.grabKeyboardFocus();
        editor.repaint();
    }

    void HardwareView::press (const Hit& hit, const juce::MouseEvent& e)
    {
        using Mode = DecaTrackEditor::StepMode;
        const bool shift = e.mods.isShiftDown();
        const bool popup = e.mods.isPopupMenu();

        switch (hit.zone)
        {
            case Zone::PresetKit:
                if (editor.presets->open)
                    editor.closePresets();
                else
                    openMenu (Menu::PresetKit, false);
                break;

            case Zone::Project:
                if (popup)
                    editor.showSampleFolderMenu (boundsOf (hit));
                else if (shift)
                    editor.saveProject (false);
                else
                    editor.showProjectMenu (boundsOf (hit));
                break;

            case Zone::Tempo:
                if (popup)
                    editor.showSampleFolderMenu (boundsOf (hit));
                else if (editor.hostTempo)
                    editor.showMessage ("Tempo: set by the DAW");
                else
                {
                    drag = Drag::Tempo;
                    editor.dragStartTempo = editor.shownTempo();
                    editor.gestureId = ++mergeId;
                    dragStartY = toBase (e.position).y;
                }
                break;

            case Zone::Pattern: editor.showPatternMenu (boundsOf (hit)); break;
            case Zone::Undo:
                if (! editor.removeLastChainEntry())
                    editor.undoRedo (false);
                break;
            case Zone::Redo:
                if (editor.chaining())
                    editor.setStepMode (Mode::Trig);
                else
                    editor.undoRedo (true);
                break;
            case Zone::Donate: editor.openDonatePage(); break;
            case Zone::Skin: editor.showSkinMenu (boundsOf (hit)); break;
            case Zone::Chain:
                if (shift)
                    editor.stopChain();
                else
                    editor.setStepMode (Mode::Chain);
                break;
            case Zone::Mix:    toggleMixerView(); break;
            case Zone::Save:   editor.pressSavePart(); break;
            case Zone::Reload: editor.pressReloadPart(); break;
            case Zone::Part:
                if (popup)
                    editor.showPartMenu (boundsOf (hit));
                else
                    openMenu (Menu::Part, false);
                break;

            case Zone::Master:
                if (popup)
                {
                    editor.showMidiMenu ({ ControlKind::Knob, boundsOf (hit), {}, {}, kKnobMaster });
                    break;
                }

                drag = Drag::Master;
                dragStartValue = editor.knobValue (kKnobMaster);
                dragStartY = toBase (e.position).y;
                ++mergeId;
                break;

            case Zone::Level: // la piste choisie
            case Zone::LevelKnob:
                if (popup)
                {
                    editor.showMidiMenu ({ ControlKind::Knob, boundsOf (hit), {}, {}, kKnobLevel });
                    break;
                }

                drag = Drag::Level;
                dragTrack = hit.zone == Zone::Level ? editor.selectedTrack : hit.index;
                dragStartValue = session::levelDbToKnob (editor.project.trackMix (dragTrack).levelDb);
                dragStartY = toBase (e.position).y;
                ++mergeId;
                break;
            case Zone::MuteKey: editor.pressTrack (hit.index, true); break;
            case Zone::SoloKey: editor.toggleSolo (hit.index); break;

            case Zone::OctaBadge:
            case Zone::OctaRow:
            case Zone::OctaGoTo:
            case Zone::OctaDone:
            case Zone::OctaBack:
            case Zone::MachineBox: pressOcta (hit); break;

            case Zone::ExportOpen:
            case Zone::ExportDone:
            case Zone::ExportBack: pressSetExport (hit); break;

            case Zone::ScreenSlots: editor.setStepMode (Mode::Slots); break;
            case Zone::ScreenLoad:  editor.openBrowser(); break;
            case Zone::ScreenMonitor: editor.toggleMonitor(); break;
            case Zone::ScreenEdit:  editor.toggleSliceEditor(); break;

            case Zone::Strip: pressTrackKey (hit.index, e); break;
            case Zone::Page:  pressPage (hit.index); break;
            case Zone::Knob:  startKnob (kKnobFirstParam + hit.index, e); break;

            case Zone::SceneA:
            case Zone::SceneB: editor.pressSideKey (hit.zone == Zone::SceneA ? 0 : 1, shift); break;
            case Zone::Fader:
                if (popup)
                {
                    editor.showMidiMenu ({ ControlKind::Fader, boundsOf (hit), {}, {} });
                    break;
                }

                drag = Drag::Fader;
                editor.processor.beginCrossfaderGesture();
                editor.dragCrossfader ({ ControlKind::Fader, boundsOf (hit), {}, {} }, toBase (e.position).x);
                break;

            case Zone::Copy:
                if (popup)
                    editor.showNoteRecordMenu (boundsOf (hit));
                else if (shift)
                    editor.transportClipboard (0);
                else if (e.mods.isCommandDown())
                    editor.toggleNoteRecord();
                else
                    editor.toggleGridRecord();
                break;
            case Zone::Play:
                if (shift)
                    editor.transportClipboard (1);
                else
                    editor.togglePlay (true);
                break;
            case Zone::Stop:
                if (popup)
                    editor.showOneShotMenu (boundsOf (hit));
                else if (shift)
                    editor.transportClipboard (2);
                else
                    editor.togglePlay (false);
                break;
            case Zone::Tap:      editor.tapTempo(); break;
            case Zone::Click:    editor.pressClickKey (shift); break;
            case Zone::Fill:     editor.pressFill (shift); break;
            case Zone::Freeze:   editor.pressFreeze (true); break; // à bascule : les pads deviennent les R.TRIG du delay
            case Zone::KeyMode:  openMenu (Menu::TrigMode, false); break;
            case Zone::KeyPtn:   editor.setStepMode (Mode::PickPattern); break;
            case Zone::KeyBank:  editor.setStepMode (Mode::PickBank); break;
            case Zone::KeyChrom:
                editor.leaveFreeze();
                editor.setStepMode (Mode::Chrom);

                if (popup) // clic droit : la gamme de la piste
                    editor.showScaleMenu (boundsOf (hit));

                break;
            case Zone::Rec:
                if (popup) // clic droit : apprendre une note MIDI
                    editor.showRecNoteMenu (hit.index, boundsOf (hit));
                else
                    editor.pressRecKey (kRecCommands[hit.index], shift);
                break;
            case Zone::StepPage: // selon le mode : octave, bank de la chaîne, sinon la page
                if (! shift && editor.chaining())
                    editor.viewedBank = (editor.viewedBank + 1) % model::kNumBanks;
                else if (! shift && pads() == Pads::Play && editor.stepMode == Mode::Chrom)
                    editor.cycleOctave();
                else
                    editor.pressStepPage (shift);
                break;
            case Zone::Pad:      pressPad (hit.index, e); break;
            case Zone::SeqGroup:
            case Zone::SeqRuler:
            case Zone::SeqTrack:
            case Zone::SeqName:
            case Zone::SeqMute:
            case Zone::SeqSolo:
            case Zone::SeqLevel:
            case Zone::SeqStep:  pressSequencer (hit, e); break;
            default:             pressScreen (hit, e); break;
        }
    }

    // Pads du bas : des pas quand REC est allumé (poser, sélectionner), sinon les pistes ou les touches du mode.
    void HardwareView::pressPad (int index, const juce::MouseEvent& e)
    {
        using Mode = DecaTrackEditor::StepMode;
        const bool shift = e.mods.isShiftDown();

        if (pads() != Pads::Steps)
        {
            // Sous REC, CHROM, SLICE et SLOT jouent le pas sélectionné : clic droit sur un pad le quitte.
            if (pads() == Pads::Play && editor.gridRecord && editor.lockStep >= 0 && e.mods.isPopupMenu())
            {
                editor.deselectSteps();
                return;
            }

            editor.pressStep (index, false); // le mode choisit ce que fait la touche
            return;
        }

        if (shift) // le pattern finit sur ce pas
        {
            editor.pressStep (index, true);
            return;
        }

        if (e.mods.isPopupMenu())
        {
            editor.selectLockStep (index, false, e.mods.isCommandDown());
            return;
        }

        const int step = editor.stepPage * kNumSteps + index;

        if (step >= editor.trackLength())
            return;

        if (editor.stepMode == Mode::Record)
        {
            editor.toggleRecordStep (step);
            return;
        }

        drag = Drag::Paint;
        paintValue = ! session::hasTrig (editor.project, editor.editRef(), editor.selectedTrack, step);
        ++mergeId;
        paintStep (index);
    }

    void HardwareView::paintStep (int key)
    {
        const int step = editor.stepPage * kNumSteps + key;
        const int track = editor.selectedTrack;
        const auto ref = editor.editRef();

        if (step >= editor.trackLength() || session::hasTrig (editor.project, ref, track, step) == paintValue)
            return;

        editor.processor.editProject ("Trig T" + std::to_string (track + 1), [&] (model::Project& p)
        {
            session::toggleTrig (p, ref, track, step);
        }, mergeId);
        editor.refreshProject();
    }
}
