#include "InspectorView.h"
#include "GridStyle.h"
#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "SampleBrowser.h"


// Inspecteur : l'éditeur de slices et la liste des slots, à la place des panneaux de réglages.
namespace decatrack::ui
{
    using grid::lcd;
    using grid::mono;
    using grid::text;

    namespace
    {
        constexpr float kKnobSensitivity = 0.006f, kFineSensitivity = 0.0015f;
        constexpr int kColumns = 4;

        juce::Rectangle<float> slotCell (int i) noexcept
        {
            return { 18.0f + (float) (i % kColumns) * 318.0f, 252.0f + (float) (i / kColumns) * 50.0f, 310.0f, 42.0f };
        }

        juce::Rectangle<float> slotLoad() noexcept { return { 490.0f, 212.0f, 90.0f, 30.0f }; }
        juce::Rectangle<float> slotClear() noexcept { return { 588.0f, 212.0f, 90.0f, 30.0f }; }
    }

    InspectorView::View InspectorView::view() const
    {
        if (editor.browser->open)
            return View::Browser;

        if (editor.sliceEditor)
            return View::Slices;

        if (editor.stepMode == DecaTrackEditor::StepMode::Slots)
            return View::Slots;

        return mixerShown ? View::Mixer : View::Closed;
    }

    // p : repère du contenu (celui du dessin et de toBase).
    int InspectorView::slotCellInContent (juce::Point<float> p) const
    {
        if (view() == View::Slots)
            for (int i = 0; i < kNumSteps; ++i)
                if (slotCell (i).contains (p))
                    return i;

        return -1;
    }

    // ---- Slots -----------------------------------------------------------------------------------

    void InspectorView::pressSlots (juce::Point<float> pos)
    {
        if (const int cell = slotCellInContent (pos); cell >= 0)
            editor.pressSlotStep (cell); // donne le slot à la piste (ou le verrouille) et le joue
        else if (slotLoad().contains (pos))
            editor.chooseSlotFile();
        else if (slotClear().contains (pos))
            editor.clearCurrentSlot();
        else if (headerKey (Zone::StripPrev).contains (pos) || headerKey (Zone::StripNext).contains (pos))
            editor.stepSlotPage(); // les deux sens reviennent au début après la dernière page
        else if (headerKey (Zone::StripDone).contains (pos))
            editor.setStepMode (DecaTrackEditor::StepMode::Trig);
    }

    void InspectorView::drawSlots (juce::Graphics& g) const
    {
        const auto info = editor.makeScreenInfo();
        drawKey (g, { ControlKind::Key, slotLoad(), "LOAD", {}, -1, Icon::None, true }, {});
        drawKey (g, { ControlKind::Key, slotClear(), "CLEAR", {}, -1 }, {});
        drawKey (g, { ControlKind::Key, headerKey (Zone::StripNext), {}, {}, -1, Icon::Right }, {});
        drawKey (g, { ControlKind::Key, headerKey (Zone::StripDone), "DONE", {}, -1, Icon::None, true }, {});
        text (g, editor.currentListStreamed() ? "STATIC SLOTS" : "FLEX SLOTS  (last page: recorders)", { 700, 212, 420, 30 },
              mono (13.0f, true), colours::lcdInk, juce::Justification::centredLeft);

        for (int i = 0; i < info.slotList.size(); ++i)
        {
            const auto box = slotCell (i);
            const bool current = i == info.slotCurrent;
            lcd (g, box, current ? colours::accent : colours::lcdBorder);
            text (g, info.slotList[i], box.reduced (10.0f, 0.0f), mono (13.0f, current), current ? colours::accent : colours::lcdInk,
                  juce::Justification::centredLeft);
        }
    }
}
