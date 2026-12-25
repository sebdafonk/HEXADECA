#include "InspectorView.h"
#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <decatrack/core/session/ControlMapping.h>

// Grand écran : souris et aide au survol. L'éditeur de sample, les slots, le mixer et le navigateur ont
// chacun leurs gestes dans leur fichier.
namespace decatrack::ui
{
    void InspectorView::mouseDown (const juce::MouseEvent& e)
    {
        editor.grabKeyboardFocus();

        const auto pos = toBase (e.position);
        const bool shift = e.mods.isShiftDown();
        const auto shown = view();
        drag = Drag::None;

        // Le mixer occupe tout le grand écran, sa bande du haut comprise (pas d'onglets dessous).
        if (shown == View::Mixer)
            pressMixer (pos, shift);
        else if (shown == View::Browser && (pos.y >= 244.0f || pos.x >= 484.0f))
            pressBrowser (pos);
        else if (shown == View::Slots && (pos.x >= 484.0f || pos.y >= 244.0f))
            pressSlots (pos);
        else if (shown == View::Slices && pos.y >= 244.0f && pos.y < kChipTop - 6.0f)
            pressSlices (pos, e);
        else
        {
            pressed = hitAt (pos);

            switch (pressed.zone)
            {
                case Zone::Tab:
                {
                    if (editor.stepMode == DecaTrackEditor::StepMode::Record)
                        editor.setStepMode (DecaTrackEditor::StepMode::Trig);

                    const int kPages[] = { session::kSrcPage, session::kAmpPage, session::kLfoPage, editor.fx1Page() };
                    mixerShown = false; // un onglet referme les slices, les slots et le navigateur
                    editor.closeBrowser();

                    if (editor.sliceEditor || editor.stepMode == DecaTrackEditor::StepMode::Slots)
                        editor.setStepMode (DecaTrackEditor::StepMode::Trig);

                    editor.page = kPages[pressed.panel];
                    break;
                }

                case Zone::StepText:   editor.showConditionMenu (onScreen (headerKey (Zone::StepText))); break;
                case Zone::MicroEarly: editor.nudgeMicroTiming (-1, shift); break;
                case Zone::MicroLate:  editor.nudgeMicroTiming (1, shift); break;
                case Zone::CondPrev:   editor.nudgeCondition (-1, shift); break;
                case Zone::CondNext:   editor.nudgeCondition (1, shift); break;
                case Zone::Clear:      editor.clearLockStep(); break;
                case Zone::Slide:      editor.toggleSlide(); break;
                case Zone::Trigless:   editor.toggleTrigless (shift); break;
                case Zone::OneShot:    editor.toggleOneShot(); break;
                case Zone::StripPrev:
                case Zone::StripNext:
                case Zone::StripDone:  pressStrip (pressed); break;
                case Zone::Knob:
                case Zone::None:       break;
            }
        }

        editor.repaint();
    }

    void InspectorView::mouseDrag (const juce::MouseEvent& e)
    {
        const auto pos = toBase (e.position);

        if (view() == View::Browser)
            dragBrowser (pos, e);
        else if (view() == View::Slices)
            dragSlices (pos, e);
        else if (view() == View::Mixer && drag != Drag::None)
            dragMixer (pos);
        else
            return;

        editor.repaint();
    }

    void InspectorView::mouseUp (const juce::MouseEvent& e)
    {
        if (view() == View::Browser)
            releaseBrowser (e);

        if (drag == Drag::Zoom && ! zoomMoved)
            editor.showSliceMenu(); // simple clic droit

        drag = Drag::None;
        editor.releasePlayedKey(); // slot joué au clic, relâché
        editor.repaint();
    }

    void InspectorView::mouseDoubleClick (const juce::MouseEvent& e)
    {
        const auto shown = view();

        if (shown == View::Mixer)
            resetMixer (toBase (e.position));
        else if (shown == View::Browser)
            doubleClickBrowser (toBase (e.position));
        else if (shown == View::Slots) // double-clic sur un slot : l'éditeur de sample règle son WAV (le 1er clic l'a choisi)
        {
            if (slotCellInContent (toBase (e.position)) >= 0 && ! e.mods.isPopupMenu())
                editor.toggleSliceEditor();
        }
        else
            return;

        editor.repaint();
    }

    void InspectorView::mouseMove (const juce::MouseEvent& e)
    {
        juce::String hint;

        switch (hitAt (toBase (e.position)).zone)
        {
            case Zone::StepText:   hint = "Click: choose the trig condition  -  right-click a step to select it"; break;
            case Zone::MicroEarly:
            case Zone::MicroLate:  hint = "Micro-timing of the selected step  -  Shift+click: on time"; break;
            case Zone::CondPrev:
            case Zone::CondNext:   hint = "Condition of the selected step  -  Shift+click: none"; break;
            case Zone::Clear:      hint = "Remove the p-locks of the selected step (Delete)"; break;
            case Zone::Slide:      hint = "Slide: locked values glide from this step to the next trig"; break;
            case Zone::Trigless:   hint = "Trigless trig: no sample, LFOs and filter envelope restart  -  again: sample trig (Shift: trigless lock)"; break;
            case Zone::OneShot:    hint = "One-shot: plays once, until re-armed (Enter, or Stop while stopped)"; break;
            case Zone::Tab:
            case Zone::Knob:
            case Zone::StripPrev:
            case Zone::StripNext:
            case Zone::StripDone:
            case Zone::None:       break;
        }

        setHint (hint);
    }
}
