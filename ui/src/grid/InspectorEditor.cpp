#include "InspectorView.h"
#include "GridStyle.h"
#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <cmath>

// Éditeur de sample (inspecteur, onglet SRC, double-clic sur la forme d'onde) : à gauche la forme d'onde
// et les encodeurs A..F de la page, au milieu le cadre vert sur noir qui liste les lignes de la page et les
// cinq boutons TRIM, SLICE, EDIT, ATTR, FILE, à droite l'état du sample. Logique : EditorSample*.cpp.
namespace decatrack::ui
{
    using grid::lcd;
    using grid::mono;
    using grid::text;

    namespace
    {
        constexpr float kKnobSensitivity = 0.006f, kFineSensitivity = 0.0015f;
        constexpr int kVisibleRows = 8;
        constexpr float kRowHeight = 16.0f;
        const juce::Colour kGreen { 0xff3dff7a };
        const juce::Colour kBlack { 0xff020604 };

        juce::Rectangle<float> waveBox() noexcept { return { 18.0f, 248.0f, 506.0f, 136.0f }; }
        juce::Rectangle<float> waveArea() noexcept { return waveBox().reduced (10.0f, 8.0f).withTrimmedTop (18.0f); }
        juce::Rectangle<float> sliceValue (int k) noexcept { return { 20.0f + (float) k * 84.0f, 388.0f, 78.0f, 32.0f }; }
        juce::Rectangle<float> sliceKnob (int k) noexcept { return { sliceValue (k).getCentreX() - 19.0f, 424.0f, 38.0f, 38.0f }; }
        juce::Rectangle<float> menuBox() noexcept { return { 534.0f, 248.0f, 506.0f, 136.0f }; }
        juce::Rectangle<float> pageKey (int i) noexcept { return { 534.0f + (float) i * 103.0f, 392.0f, 94.0f, 34.0f }; }
        juce::Rectangle<float> sidePanel() noexcept { return { 1050.0f, 248.0f, 232.0f, 136.0f }; }
        juce::Rectangle<float> slotsKey() noexcept { return { 1062.0f, 392.0f, 208.0f, 34.0f }; }
        // Flèches de défilement du cadre (visibles seulement quand la liste dépasse).
        juce::Rectangle<float> scrollUpBox() noexcept { return { menuBox().getRight() - 28.0f, menuBox().getY() + 2.0f, 26.0f, 20.0f }; }
        juce::Rectangle<float> scrollDownBox() noexcept { return { menuBox().getRight() - 28.0f, menuBox().getBottom() - 22.0f, 26.0f, 20.0f }; }
        // Une liste qui défile laisse à droite la colonne des flèches (hors de la surbrillance).
        juce::Rectangle<float> rowBox (int visibleIndex, int count) noexcept
        {
            const float arrows = count > kVisibleRows ? 26.0f : 0.0f;
            return { menuBox().getX() + 4.0f, menuBox().getY() + 5.0f + (float) visibleIndex * kRowHeight, menuBox().getWidth() - 8.0f - arrows, kRowHeight };
        }

        const char* const kPageNames[] = { "TRIM", "SLICE", "EDIT", "ATTR", "FILE" };
    }

    // Première ligne montrée : celle de la molette, ramenée dans la liste, et qui garde la ligne choisie visible.
    static int firstRow (int scroll, int selected, int count) noexcept
    {
        int first = juce::jlimit (0, juce::jmax (0, count - kVisibleRows), scroll);

        if (selected < first) first = selected;
        if (selected >= first + kVisibleRows) first = selected - kVisibleRows + 1;
        return juce::jlimit (0, juce::jmax (0, count - kVisibleRows), first);
    }

    // ---- Souris ----------------------------------------------------------------------------------

    void InspectorView::pressSlices (juce::Point<float> pos, const juce::MouseEvent& e)
    {
        const auto wave = waveArea();

        if (wave.contains (pos)) // repère ; clic droit : menu, ou zoom en glissant
        {
            const float screen = (pos.x - wave.getX()) / wave.getWidth();
            editor.moveSliceMarker (editor.sliceViewToSample (screen));
            drag = e.mods.isPopupMenu() ? Drag::Zoom : Drag::Marker;
            zoomMoved = false;
            zoomStart = pos;
            zoomFrom = editor.sliceZoom;
            zoomAnchor = editor.sliceMarker;
            return;
        }

        for (int i = 0; i < 5; ++i)
            if (pageKey (i).contains (pos))
            {
                editor.setSamplePage (static_cast<DecaTrackEditor::SamplePage> (i));
                return;
            }

        if (slotsKey().contains (pos))
        {
            editor.setStepMode (DecaTrackEditor::StepMode::Slots);
            return;
        }

        if (menuBox().contains (pos))
        {
            const auto rows = editor.sampleMenu();
            const int first = firstRow (editor.sampleScroll, editor.sampleRow, (int) rows.size());

            if ((int) rows.size() > kVisibleRows) // flèches ▲ et ▼ : une ligne par clic
            {
                const bool up = first > 0 && scrollUpBox().contains (pos);
                const bool down = first + kVisibleRows < (int) rows.size() && scrollDownBox().contains (pos);

                if (up || down)
                {
                    scrollMenu ((int) rows.size(), up ? -1 : 1);
                    editor.repaint();
                    return;
                }
            }

            for (int i = 0; i < kVisibleRows && first + i < (int) rows.size(); ++i)
                if (rowBox (i, (int) rows.size()).contains (pos))
                {
                    // Un clic choisit la ligne, le double-clic l'exécute (pas d'effacement par mégarde).
                    if (e.getNumberOfClicks() == 2)
                        editor.pressSampleRow (first + i);
                    else
                        editor.sampleRow = first + i;

                    editor.sampleScroll = first;

                    if (editor.samplePage == DecaTrackEditor::SamplePage::Attr && editor.sampleSub == 0)
                    {
                        drag = Drag::Attr; // glisser vers le haut ou le bas change la valeur
                        dragStartY = pos.y;
                        attrSteps = 0;
                    }

                    return;
                }

            return;
        }

        for (int k = 0; k < kNumParams; ++k)
            if (sliceKnob (k).expanded (6.0f).contains (pos) || sliceValue (k).contains (pos))
            {
                if (e.mods.isPopupMenu())
                {
                    editor.showMidiMenu ({ ControlKind::Knob, onScreen (sliceKnob (k)), {}, {}, kKnobFirstParam + k });
                    return;
                }

                drag = Drag::Knob;
                pressed = { Zone::Knob, 0, k };
                ++mergeId;
                editor.beginKnobGesture();
                dragStartValue = editor.knobValue (kKnobFirstParam + k);
                dragStartY = pos.y;
                return;
            }
    }

    void InspectorView::dragSlices (juce::Point<float> pos, const juce::MouseEvent& e)
    {
        const auto wave = waveArea();

        if (drag == Drag::Marker)
            editor.moveSliceMarker (editor.sliceViewToSample ((pos.x - wave.getX()) / wave.getWidth()));
        else if (drag == Drag::Knob)
        {
            const float sensitivity = editor.fineDrag (e.mods) ? kFineSensitivity : kKnobSensitivity;
            editor.setKnobValue (kKnobFirstParam + pressed.knob, dragStartValue + (dragStartY - pos.y) * sensitivity, mergeId);
        }
        else if (drag == Drag::Attr)
        {
            const int steps = (int) std::floor ((dragStartY - pos.y) / 7.0f); // un cran tous les 7 points

            if (steps != attrSteps)
            {
                editor.stepSampleValue (steps - attrSteps, e.mods.isShiftDown());
                attrSteps = steps;
            }
        }
        else if (drag == Drag::Zoom) // haut : zoom avant ; gauche / droite : la forme d'onde suit la souris
        {
            const float rise = zoomStart.y - pos.y, shift = pos.x - zoomStart.x;
            zoomMoved = zoomMoved || std::abs (rise) > 3.0f || std::abs (shift) > 3.0f;

            if (! zoomMoved)
                return;

            const float screen = (zoomStart.x - wave.getX()) / wave.getWidth();
            editor.sliceZoom = juce::jlimit (1.0f, 64.0f, zoomFrom * std::exp2 (rise / 40.0f));
            const float length = 1.0f / editor.sliceZoom;
            editor.sliceView = juce::jlimit (0.0f, 1.0f - length, zoomAnchor - (screen + shift / wave.getWidth()) * length);
        }
    }

    // Fait défiler la liste du cadre de delta lignes ; la ligne choisie suit la fenêtre (sans rien exécuter).
    void InspectorView::scrollMenu (int count, int delta)
    {
        const int maxFirst = juce::jmax (0, count - kVisibleRows);
        const int first = juce::jlimit (0, maxFirst, firstRow (editor.sampleScroll, editor.sampleRow, count) + delta);
        editor.sampleScroll = first;
        editor.sampleRow = juce::jlimit (first, juce::jmin (count - 1, first + kVisibleRows - 1), editor.sampleRow);
    }

    void InspectorView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
    {
        const auto pos = toBase (e.position);
        const auto wave = waveArea();
        const float delta = std::abs (wheel.deltaY) > std::abs (wheel.deltaX) ? wheel.deltaY : -wheel.deltaX;

        if (view() == View::Browser && delta != 0.0f)
        {
            wheelBrowser (pos, delta);
            return;
        }

        if (view() != View::Slices || delta == 0.0f)
            return;

        if (menuBox().contains (pos)) // ATTR : la valeur ; sinon la liste défile
        {
            if (editor.samplePage == DecaTrackEditor::SamplePage::Attr && editor.sampleSub == 0)
                editor.stepSampleValue (delta > 0.0f ? 1 : -1, e.mods.isShiftDown());
            else
                scrollMenu ((int) editor.sampleMenu().size(), delta > 0.0f ? -1 : 1);

            editor.repaint();
            return;
        }

        if (! wave.contains (pos))
            return;

        if (e.mods.isShiftDown() || std::abs (wheel.deltaX) > std::abs (wheel.deltaY)) // défiler
        {
            const float length = 1.0f / editor.sliceZoom;
            editor.sliceView = juce::jlimit (0.0f, 1.0f - length, editor.sliceView - delta * length * 0.5f);
        }
        else
            editor.setSliceZoom (editor.sliceZoom * (delta > 0.0f ? 1.25f : 0.8f),
                                 editor.sliceViewToSample ((pos.x - wave.getX()) / wave.getWidth()));

        editor.repaint();
    }

    // ---- Dessin ----------------------------------------------------------------------------------

    void InspectorView::drawSlices (juce::Graphics& g) const
    {
        const auto info = editor.makeScreenInfo();
        const auto box = waveBox();
        const auto wave = waveArea();
        lcd (g, box, colours::teal);
        text (g, info.slotText + "  " + info.fileName, box.reduced (10.0f, 5.0f).withHeight (18.0f), mono (12.0f, true), colours::lcdInk,
              juce::Justification::centredLeft);

        if (! info.overview.empty())
        {
            // Aperçu entier, ou déjà calculé pour la vue zoomée.
            const float width = wave.getWidth() / (float) info.overview.size();
            g.setColour (colours::lcdInk.withAlpha (0.85f));

            for (size_t i = 0; i < info.overview.size(); ++i)
            {
                const float h = juce::jmax (1.0f, info.overview[i] * wave.getHeight());
                g.fillRect (wave.getX() + (float) i * width, wave.getCentreY() - h * 0.5f, juce::jmax (1.0f, width - 0.4f), h);
            }
        }

        drawSliceMarks (g, wave, info);
        drawPlayheads (g, wave, info);

        for (int k = 0; k < kNumParams; ++k)
        {
            lcd (g, sliceValue (k));
            const auto ink = colours::lcdInk.withAlpha (info.active[(size_t) k] ? 1.0f : 0.35f);
            text (g, info.paramNames[(size_t) k], sliceValue (k).withHeight (16.0f).translated (0, 1), mono (11.0f, true), ink);
            text (g, info.paramValues[(size_t) k], sliceValue (k).withTrimmedTop (15.0f), mono (10.0f), ink);
            drawKnob (g, { ControlKind::Knob, sliceKnob (k), {}, {}, kKnobFirstParam + k }, info.knobs[(size_t) k]);
        }

        // Cadre des lignes : vert sur noir, la ligne choisie en négatif.
        const auto frame = menuBox();
        g.setColour (kBlack);
        g.fillRoundedRectangle (frame, 4.0f);
        g.setColour (kGreen.withAlpha (0.45f));
        g.drawRoundedRectangle (frame.reduced (0.5f), 4.0f, 1.0f);

        const auto rows = editor.sampleMenu();
        const int first = firstRow (editor.sampleScroll, editor.sampleRow, (int) rows.size());

        for (int i = 0; i < kVisibleRows && first + i < (int) rows.size(); ++i)
        {
            const auto& row = rows[(size_t) (first + i)];
            const bool current = first + i == editor.sampleRow;
            const auto r = rowBox (i, (int) rows.size());
            const auto ink = current ? kBlack : kGreen.withAlpha (row.enabled ? 1.0f : 0.35f);

            if (current)
            {
                g.setColour (kGreen.withAlpha (row.enabled ? 1.0f : 0.5f));
                g.fillRect (r.reduced (0.0f, 0.5f));
            }

            text (g, row.label, r.reduced (6.0f, 0.0f), mono (12.0f, current), ink, juce::Justification::centredLeft);

            if (row.value.isNotEmpty())
                text (g, row.value, r.reduced (22.0f, 0.0f), mono (12.0f, true), ink, juce::Justification::centredRight);

            if (row.marked) // réglage prioritaire : flèche
            {
                juce::Path arrow;
                const float cx = r.getRight() - 10.0f, cy = r.getCentreY();
                arrow.addTriangle (cx + 4.0f, cy - 4.0f, cx + 4.0f, cy + 4.0f, cx - 3.0f, cy);
                g.setColour (ink);
                g.fillPath (arrow);
            }
        }

        if ((int) rows.size() > kVisibleRows) // la liste défile : ▲ et ▼ cliquables, éteintes en butée
        {
            const auto arrow = [&] (juce::Rectangle<float> box, bool pointsDown, bool on)
            {
                juce::Path triangle;
                const float cx = box.getCentreX(), cy = box.getCentreY(), w = 6.0f, h = 4.5f;

                if (pointsDown)
                    triangle.addTriangle (cx - w, cy - h, cx + w, cy - h, cx, cy + h);
                else
                    triangle.addTriangle (cx - w, cy + h, cx + w, cy + h, cx, cy - h);

                g.setColour (kGreen.withAlpha (on ? 1.0f : 0.2f));
                g.fillPath (triangle);
            };

            arrow (scrollUpBox(), false, first > 0);
            arrow (scrollDownBox(), true, first + kVisibleRows < (int) rows.size());
        }

        for (int i = 0; i < 5; ++i)
            drawKey (g, { ControlKind::Key, pageKey (i), kPageNames[i], {}, -1, Icon::None,
                          static_cast<int> (editor.samplePage) == i }, {});

        // État du sample.
        const auto side = sidePanel();
        lcd (g, side);
        text (g, "SAMPLE", side.reduced (10.0f, 5.0f).withHeight (18.0f), mono (12.0f, true), colours::lcdInk, juce::Justification::centredLeft);
        text (g, info.prompt, side.reduced (10.0f, 0.0f).withTrimmedTop (28.0f).withHeight (18.0f), mono (11.0f), colours::lcdInk.withAlpha (0.8f),
              juce::Justification::centredLeft);
        text (g, "Click: marker  -  wheel: zoom", side.reduced (10.0f, 0.0f).withTrimmedTop (70.0f).withHeight (16.0f), mono (10.0f),
              colours::lcdInk.withAlpha (0.5f), juce::Justification::centredLeft);
        text (g, "right-click drag: zoom", side.reduced (10.0f, 0.0f).withTrimmedTop (86.0f).withHeight (16.0f), mono (10.0f),
              colours::lcdInk.withAlpha (0.5f), juce::Justification::centredLeft);
        drawKey (g, { ControlKind::Key, slotsKey(), "SLOTS", {}, -1, Icon::None, true }, {});
    }
}
