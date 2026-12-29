#include "HardwareView.h"
#include "HardwareGeometry.h"
#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <decatrack/core/session/ControlMapping.h>
#include <decatrack/core/session/FxMapping.h>
#include <decatrack/core/session/PatternEditing.h>

// Façade matérielle : touches de piste et de page, encodeurs, écran, glisser, relâchement et double-clic.
namespace decatrack::ui
{
    namespace
    {
        constexpr float kKnobSensitivity = 0.006f, kFineSensitivity = 0.0015f;
    }

    void HardwareView::pressTrackKey (int track, const juce::MouseEvent& e)
    {
        if (e.mods.isPopupMenu()) // Cue (sortie de pré-écoute)
        {
            editor.toggleCue (track);
            return;
        }

        if (e.mods.isCommandDown())
            editor.toggleSolo (track);
        else
            editor.pressTrack (track, e.mods.isShiftDown());
    }

    // Une touche de page : sa première sous-page, puis les suivantes à chaque nouvel appui. FX1 et FX2 :
    // un nouvel appui ouvre la liste des effets (celle de FX1 propose aussi le filtre et l'EQ).
    void HardwareView::pressPage (int key)
    {
        const bool fromDeck = deckOpen() || octaList; // liste des pistes non conformes : elle se ferme aussi
        closeDeck();
        closeOcta();

        // Touches : SRC, AMP, LFO, FX1, FX2.
        constexpr int kMain[] = { session::kSrcPage, session::kAmpPage, session::kLfoPage, session::kFx1Page, session::kFx1Page + 1 };
        const int main = kMain[key];

        if (editor.stepMode == DecaTrackEditor::StepMode::Record)
            editor.setStepMode (DecaTrackEditor::StepMode::Trig);

        const int pageBeforePress = editor.page;
        const bool alreadyThere = session::pageKey (pageBeforePress) == main;
        editor.page = main == session::kFx1Page ? editor.fx1Page() : main;

        if (! alreadyThere || fromDeck) // on revient du grand écran : la page, pas sa suivante
            return;

        if (main >= session::kFx1Page && model::isMidiMachine (editor.sound (editor.selectedTrack).machine))
        {
            // Machine MIDI : pas de liste d'effets audio ; un nouvel appui alterne CTRLn et ses numéros de CC.
            const int typePage = session::kFx1TypePage + (main - session::kFx1Page);
            editor.page = pageBeforePress == typePage ? main : typePage;
            return;
        }

        if (main >= session::kFx1Page)
        {
            editor.showFxTypeMenu (main - session::kFx1Page, boundsOf ({ Zone::Page, key }));
            return;
        }

        const auto list = subPages();

        for (size_t i = 0; i < list.size(); ++i) // la suivante de celle qu'on quittait
            if (list[i].page == pageBeforePress)
            {
                editor.page = list[(i + 1) % list.size()].page;
                return;
            }
    }

    void HardwareView::startKnob (int knob, const juce::MouseEvent& e)
    {
        if (e.mods.isPopupMenu())
        {
            editor.showMidiMenu ({ ControlKind::Knob, hw::knob (knob - kKnobFirstParam), {}, {}, knob });
            return;
        }

        // Mode Octatrack : MACH montre les machines permises.
        if (editor.project.octatrack
            && session::pageSetupKnob (editor.shownPage(), knob - kKnobFirstParam) == session::SetupKnob::Machine)
            showMachinePanel();

        drag = Drag::Knob;
        dragKnob = knob;
        editor.beginKnobGesture();
        dragStartValue = editor.knobValue (knob);
        dragStartY = toBase (e.position).y;
        ++mergeId;
    }

    void HardwareView::pressScreen (const Hit& hit, const juce::MouseEvent& e)
    {
        const bool shift = e.mods.isShiftDown();

        switch (hit.zone)
        {
            case Zone::Cell:
                startKnob (hit.index >= kNumParams ? kKnobSend : kKnobFirstParam + hit.index, e);
                break;

            case Zone::SubPage:
                editor.page = subPages()[(size_t) hit.index].page;
                break;

            case Zone::Graph:
                if (editor.shownPage() == session::kMidiArpSetupPage) // pas de l'arpégiateur : clic = on / off, glisser = décalage
                {
                    const auto pos = toBase (e.position);
                    drag = Drag::ArpStep;
                    arpMoved = false;
                    arpStartY = pos.y;
                    arpStep = juce::jlimit (0, model::kNumArpSteps - 1,
                                            (int) ((pos.x - hw::kGraph.getX()) / hw::kGraph.getWidth() * (float) model::kNumArpSteps));
                    editor.gestureId = ++mergeId;
                }
                else if (editor.page == session::kLfoDesignPage)
                {
                    drag = Drag::Design;
                    editor.gestureId = ++mergeId;
                    editor.editDesignAt (toBase (e.position), hw::kGraph);
                }
                break;

            case Zone::CondList:   editor.showConditionMenu (boundsOf (hit)); break;
            case Zone::SceneClear: editor.clearSceneTrackLocks(); break;
            case Zone::CondPrev:   editor.nudgeCondition (-1, shift); break;
            case Zone::CondNext:   editor.nudgeCondition (1, shift); break;
            case Zone::MicroEarly: editor.nudgeMicroTiming (-1, shift); break;
            case Zone::MicroLate:  editor.nudgeMicroTiming (1, shift); break;
            case Zone::Slide:      editor.toggleSlide(); break;
            case Zone::Trigless:   editor.toggleTrigless (shift); break;
            case Zone::OneShot:    editor.toggleOneShot(); break;
            case Zone::Clear:      editor.clearLockStep(); break;
            default:               break;
        }
    }

    void HardwareView::mouseDrag (const juce::MouseEvent& e)
    {
        const auto pos = toBase (e.position);
        const float rise = dragStartY - pos.y;
        const float value = dragStartValue + rise * (editor.fineDrag (e.mods) ? kFineSensitivity : kKnobSensitivity);

        switch (drag)
        {
            case Drag::Paint:
                for (int i = 0; i < kNumSteps; ++i)
                    if (sequencer() ? hw::seqStepBand (i).contains (pos.x) : hw::pad (i).contains (pos))
                        paintStep (i);
                break;

            case Drag::Knob:   editor.setKnobValue (dragKnob, value, mergeId); break;
            case Drag::Master: editor.setKnobValue (kKnobMaster, value, mergeId); break;
            case Drag::Tempo:  editor.dragTempo (rise, e.mods.isShiftDown()); break;
            case Drag::Fader:  editor.dragCrossfader ({ ControlKind::Fader, hw::kFader, {}, {} }, pos.x); break;
            case Drag::Design: editor.editDesignAt (pos, hw::kGraph); break;
            case Drag::ArpStep:
                if (std::abs (pos.y - arpStartY) > 3.0f || arpMoved)
                {
                    arpMoved = true;
                    const auto area = hw::kGraph.withTrimmedTop (24.0f);
                    editor.setArpOffset (arpStep, juce::roundToInt ((area.getCentreY() - pos.y) / (area.getHeight() * 0.5f) * 24.0f));
                }
                break;
            case Drag::Level:  editor.setTrackLevel (dragTrack, value, mergeId); break;
            case Drag::None:   return;
        }

        editor.repaint();
    }

    void HardwareView::mouseUp (const juce::MouseEvent&)
    {
        if (pressed.zone == Zone::Fill)
            editor.releaseFill();
        else if (pressed.zone == Zone::Rec && pressed.index == 0)
            editor.releaseRecKey();
        else if (pressed.zone == Zone::Pad)
            editor.releasePlayedKey();

        if (drag == Drag::Fader)
            editor.processor.endCrossfaderGesture();

        if (drag == Drag::ArpStep && ! arpMoved)
            editor.toggleArpStep (arpStep);

        drag = Drag::None;
        pressed = {};
        editor.repaint();
    }

    void HardwareView::mouseDoubleClick (const juce::MouseEvent& e)
    {
        const auto hit = hitAt (toBase (e.position));

        if (e.mods.isPopupMenu())
            return;

        if (hit.zone == Zone::OctaRow)
            goToRow();
        else if (hit.zone == Zone::PresetRow && ! editor.presets->picking())
        {
            editor.presetActivate();
            syncPresets();
            editor.repaint();
        }
        else if (hit.zone == Zone::Knob)
            editor.resetKnob (kKnobFirstParam + hit.index);
        else if (hit.zone == Zone::Cell)
            openEntry (hit.index);
        else if (hit.zone == Zone::LevelKnob || hit.zone == Zone::Level)
            editor.setTrackLevel (hit.zone == Zone::Level ? editor.selectedTrack : hit.index, session::levelDbToKnob (0.0f), ++mergeId);
        else if (hit.zone == Zone::Master)
            editor.resetKnob (kKnobMaster);
        else if (hit.zone == Zone::Tempo)
            openTempoEntry();
        else if (hit.zone == Zone::SeqName)
        {
            editor.openBrowser();
            syncDeck();
        }
        else if (hit.zone == Zone::SeqLevel)
            editor.setTrackLevel (hit.index, session::levelDbToKnob (0.0f), ++mergeId);
        else if (hit.zone == Zone::Graph && pickupButtons())
        {
            editor.freezePickup();
            syncDeck();
        }
        else if (hit.zone == Zone::Graph && sampleButtons())
        {
            if (editor.slotStatus.state == sample::SlotState::Ready)
                editor.toggleSliceEditor(); // l'éditeur de sample
            else
                editor.openBrowser();

            syncDeck();
        }

        editor.repaint();
    }
}
