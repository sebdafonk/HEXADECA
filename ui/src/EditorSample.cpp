#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <decatrack/core/session/SampleEdit.h>
#include <decatrack/core/session/SliceEditing.h>

// Éditeur de sample : les cinq pages (TRIM, SLICE, EDIT, ATTR, FILE) sous la forme d'onde. Chaque page
// est une liste de lignes affichée dans le cadre vert sur noir ; les encodeurs A..F changent de rôle
// avec la page. Actions des pages SLICE et TRIM ici, EDIT et FILE dans EditorSampleEdit.cpp, ATTR dans
// EditorSampleAttr.cpp.
namespace decatrack
{
    namespace
    {
        constexpr int kGrids[] = { 2, 3, 4, 6, 8, 12, 16, 24, 32, 48, 64 };
        constexpr int kBack = 1000, kView = 20, kGridMenu = 10;
    }

    DecaTrackEditor::KnobRole DecaTrackEditor::knobRole (SamplePage page, int knob) noexcept
    {
        static constexpr KnobRole roles[5][6] = {
            { KnobRole::Mark, KnobRole::Start, KnobRole::Loop, KnobRole::End, KnobRole::None, KnobRole::Zoom },        // TRIM
            { KnobRole::Mark, KnobRole::Start, KnobRole::End, KnobRole::Loop, KnobRole::Select, KnobRole::Zoom },      // SLICE
            { KnobRole::Mark, KnobRole::From, KnobRole::To, KnobRole::None, KnobRole::None, KnobRole::Zoom },          // EDIT
            { KnobRole::Level, KnobRole::Row, KnobRole::None, KnobRole::None, KnobRole::None, KnobRole::Zoom },        // ATTR
            { KnobRole::Row, KnobRole::None, KnobRole::None, KnobRole::None, KnobRole::None, KnobRole::Zoom },         // FILE
        };

        return knob >= 0 && knob < 6 ? roles[static_cast<int> (page)][knob] : KnobRole::None;
    }

    double DecaTrackEditor::sampleSeconds() const
    {
        return session::sampleSeconds (slotStatus.numFrames, slotStatus.sampleRate);
    }

    void DecaTrackEditor::setSamplePage (SamplePage newPage)
    {
        samplePage = newPage;
        sampleRow = 0;
        sampleScroll = 0;
        sampleSub = 0;

        if (newPage == SamplePage::Edit) // la zone jouée est déjà choisie : la slice, sinon le trim
        {
            model::MachineType machine;
            int slot = -1;

            if (sliceTarget (machine, slot))
            {
                const auto setup = session::withFreeSlices (project.sampleSetup (machine, slot));

                if (sliceSelected >= 0 && sliceSelected < (int) setup.points.size())
                {
                    editFrom = setup.points[(size_t) sliceSelected].start;
                    editTo = setup.points[(size_t) sliceSelected].end;
                }
                else
                {
                    editFrom = setup.trimStart;
                    editTo = setup.trimEnd;
                }
            }
        }

        repaint();
    }

    std::vector<DecaTrackEditor::MenuRow> DecaTrackEditor::sampleMenu() const
    {
        std::vector<MenuRow> rows;
        model::MachineType machine;
        int slot = -1;

        if (! sliceTarget (machine, slot))
            return rows;

        const auto setup = session::withFreeSlices (project.sampleSetup (machine, slot));
        const bool selected = sliceSelected >= 0 && sliceSelected < (int) setup.points.size();
        const auto slice = selected ? setup.points[(size_t) sliceSelected] : model::Slice {};
        const bool flex = machine == model::MachineType::Flex;
        const bool stereo = slotStatus.numChannels > 1;
        const char* const views[] = { "L+R", "LEFT", "RIGHT" };
        const auto add = [&] (const juce::String& label, int id, bool enabled = true, const juce::String& value = {})
        {
            rows.push_back ({ label, value, id, enabled, false });
        };

        if (sampleSub == 1) // nombre de slices de la grille
        {
            add ("<- BACK", kBack);

            for (const int count : kGrids)
                add (juce::String (count) + " SLICES", 100 + count);

            return rows;
        }

        if (sampleSub == 2) // calage de la grille sur les passages par zéro
        {
            add ("<- BACK", kBack);
            add ("ALIGN TO ZERO-CROSSES", 200 + gridCount);
            add ("EVEN, NO ALIGN", 100 + gridCount);
            return rows;
        }

        switch (samplePage)
        {
            case SamplePage::Trim:
                add ("SET START HERE", 1);
                add ("SET LOOP HERE", 2, sliceMarker > setup.trimStart && sliceMarker < setup.trimEnd);
                add ("SET END HERE", 3);
                add ("RESET TO DEFAULT", 4, setup.hasTrim() || setup.loopPoint >= 0.0f);
                add ("CHANGE VIEW", kView, stereo, views[viewChannel + 1]);
                break;

            case SamplePage::Slice:
                add ("ADD SLICE HERE", 1, session::sliceAt (setup, sliceMarker) < 0);
                add ("SET LOOP HERE", 2, selected && flex && sliceMarker > slice.start && sliceMarker < slice.end);
                add ("DISABLE LOOP", 3, selected && slice.loop >= 0.0f);
                add ("DELETE SLICE", 4, selected);
                add ("REVERSE SLICE", 5, selected && flex);
                add ("NORMALIZE SLICE", 6, selected);
                add ("DELETE ALL SLICES", 7, ! setup.points.empty());
                add ("CREATE SLICE GRID", kGridMenu);
                add ("CREATE LINEAR LOCKS", 8, ! setup.points.empty());
                add ("CREATE RANDOM LOCKS", 9, ! setup.points.empty());
                add ("CHANGE VIEW", kView, stereo, views[viewChannel + 1]);
                break;

            case SamplePage::Edit:
            {
                const bool touchesEdge = (editFrom <= 0.0f) != (editTo >= 1.0f);
                add ("SELECT ALL", 1);
                add ("CROP TO SELECTION", 2, editFrom > 0.0f || editTo < 1.0f);
                add ("DELETE SELECTION", 3, touchesEdge);
                add ("SAVE SELECTION AS SAMPLE", 4);
                add ("REVERSE SELECTION", 5);
                add ("FADE IN SELECTION", 6);
                add ("FADE OUT SELECTION", 7);
                add ("NORMALIZE SELECTION", 8);
                add ("SELECTION +3dB", 9);
                add ("SELECTION -3dB", 10);
                break;
            }

            case SamplePage::Attr:
                for (int row = 0; row < 7; ++row)
                {
                    const char* const names[] = { "GAIN", "LOOP MODE", "TIMESTRETCH", "ORIGINAL TEMPO", "TRIM LEN (BARS)",
                                                  "LOOP LEN (BARS)", "TRIG QUANT" };
                    rows.push_back ({ names[row], attrText (row, setup), row, true,
                                      (row == 3 && tempoPriority == session::TempoPriority::Tempo)
                                          || (row == 4 && tempoPriority == session::TempoPriority::TrimLength)
                                          || (row == 5 && tempoPriority == session::TempoPriority::LoopLength) });
                }

                break;

            case SamplePage::File:
                add ("LOAD NEW SAMPLE", 1);
                add ("SAVE SAMPLE SETTINGS", 2);
                add ("SAVE SAMPLE COPY", 3);
                add ("SAVE AND ASSIGN SAMPLE", 4);
                add ("CLEAR SLOT", 5);
                add ("REVERT TO SAVED FILE", 6);
                break;
        }

        return rows;
    }

    void DecaTrackEditor::pressSampleRow (int row)
    {
        const auto rows = sampleMenu();

        if (row < 0 || row >= (int) rows.size())
            return;

        sampleRow = row;
        const auto& item = rows[(size_t) row];

        if (samplePage == SamplePage::Attr && sampleSub == 0)
        {
            repaint();
            return; // ATTR : la molette ou l'encodeur LVL règle la valeur
        }

        if (! item.enabled)
            return;

        if (item.id == kBack)
        {
            sampleSub = 0;
            sampleRow = 0;
        }
        else if (sampleSub == 1)
        {
            gridCount = item.id - 100;
            sampleSub = 2;
            sampleRow = 1;
        }
        else if (sampleSub == 2)
        {
            sampleSub = 0;
            sampleRow = 0;
            applySliceMenu (item.id);
        }
        else if (item.id == kView)
        {
            viewChannel = viewChannel >= 1 ? -1 : viewChannel + 1;
            zoomKey = {};
        }
        else if (item.id == kGridMenu)
        {
            sampleSub = 1;
            sampleRow = 0;
            sampleScroll = 0;
        }
        else if (samplePage == SamplePage::Trim)
        {
            editSlices ([&] (model::SampleSetup& s)
            {
                const auto before = s;

                if (item.id == 1) s.trimStart = juce::jmin (sliceMarker, s.trimEnd - model::kMinTrimFraction);
                else if (item.id == 2) s.loopPoint = sliceMarker;
                else if (item.id == 3) s.trimEnd = juce::jmax (sliceMarker, s.trimStart + model::kMinTrimFraction);
                else if (item.id == 4) { s.trimStart = 0.0f; s.trimEnd = 1.0f; s.loopPoint = -1.0f; }

                session::keepPriority (s, before, tempoPriority, sampleSeconds());
            }, 0);
        }
        else if (samplePage == SamplePage::Slice)
        {
            applySliceMenu (item.id);
        }
        else if (samplePage == SamplePage::Edit)
        {
            applyEdit (item.id);
        }
        else
        {
            applyFile (item.id);
        }

        repaint();
    }
}
