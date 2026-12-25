#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <decatrack/core/session/SliceEditing.h>

#include <cmath>

// Encodeurs A..F de l'éditeur de sample et son écran : le rôle de chaque encodeur dépend de la page
// (DecaTrackEditor::knobRole). Éditeur de slices : EditorSlices.cpp.
namespace decatrack
{
    namespace
    {
        constexpr float kZoomOctaves = 6.0f; // ZOOM : x1..x64

        juce::String fraction (float v) { return juce::String (v, 3); }
    }

    float DecaTrackEditor::sliceKnobValue (int knob) const
    {
        model::MachineType machine;
        int slot = -1;

        if (! sliceTarget (machine, slot))
            return 0.0f;

        const auto setup = session::withFreeSlices (project.sampleSetup (machine, slot));
        const bool trim = samplePage == SamplePage::Trim;
        const auto role = knobRole (samplePage, knob);

        switch (role)
        {
            case KnobRole::Mark: return sliceMarker;
            case KnobRole::Zoom: return std::log2 (sliceZoom) / kZoomOctaves;
            case KnobRole::From: return editFrom;
            case KnobRole::To:   return editTo;
            case KnobRole::Row:
            {
                const int rows = (int) sampleMenu().size();
                return rows > 1 ? (float) sampleRow / (float) (rows - 1) : 0.0f;
            }
            case KnobRole::Level: return attrKnob (sampleRow, setup);
            default: break;
        }

        if (trim)
            return role == KnobRole::Start ? setup.trimStart : (role == KnobRole::End ? setup.trimEnd : juce::jmax (0.0f, setup.loopPoint));

        if (sliceSelected < 0 || sliceSelected >= (int) setup.points.size())
            return 0.0f;

        const auto& slice = setup.points[(size_t) sliceSelected];

        switch (role)
        {
            case KnobRole::Start:  return slice.start;
            case KnobRole::End:    return slice.end;
            case KnobRole::Loop:   return juce::jmax (0.0f, slice.loop);
            case KnobRole::Select: return setup.points.size() > 1 ? (float) sliceSelected / (float) (setup.points.size() - 1) : 0.0f;
            default:               return 0.0f;
        }
    }

    void DecaTrackEditor::setSliceKnob (int knob, float value, std::uint64_t mergeId)
    {
        model::MachineType machine;
        int slot = -1;

        if (! sliceTarget (machine, slot))
            return;

        const auto setup = session::withFreeSlices (project.sampleSetup (machine, slot));
        const auto role = knobRole (samplePage, knob);

        if (role == KnobRole::Mark)
        {
            moveSliceMarker (value);
            return;
        }

        if (role == KnobRole::Zoom) // autour du repère
        {
            setSliceZoom (std::exp2 (juce::jlimit (0.0f, 1.0f, value) * kZoomOctaves), sliceMarker);
            return;
        }

        if (role == KnobRole::From || role == KnobRole::To)
        {
            if (role == KnobRole::From)
                editFrom = juce::jmin (value, editTo - model::kMinTrimFraction);
            else
                editTo = juce::jmax (value, editFrom + model::kMinTrimFraction);

            return;
        }

        if (role == KnobRole::Row)
        {
            const int rows = (int) sampleMenu().size();
            sampleRow = rows > 1 ? juce::roundToInt (value * (float) (rows - 1)) : 0;
            return;
        }

        if (role == KnobRole::Level)
        {
            const int row = sampleRow;
            editSlices ([&] (model::SampleSetup& s) { attrSetKnob (row, value, s); }, mergeId);
            return;
        }

        if (samplePage == SamplePage::Trim)
        {
            editSlices ([&] (model::SampleSetup& s)
            {
                const auto before = s;

                if (role == KnobRole::Start)     s.trimStart = juce::jmin (value, s.trimEnd - model::kMinTrimFraction);
                else if (role == KnobRole::End)  s.trimEnd = juce::jmax (value, s.trimStart + model::kMinTrimFraction);
                else if (role == KnobRole::Loop) s.loopPoint = value > s.trimStart && value < s.trimEnd ? value : -1.0f;

                session::keepPriority (s, before, tempoPriority, sampleSeconds());
            }, mergeId);
            return;
        }

        if (role == KnobRole::Select)
        {
            if (! setup.points.empty())
                selectSlice (juce::roundToInt (value * (float) (setup.points.size() - 1)));

            return;
        }

        if (sliceSelected < 0 || sliceSelected >= (int) setup.points.size())
            return;

        const auto slice = setup.points[(size_t) sliceSelected];

        if (role == KnobRole::Start || role == KnobRole::End)
        {
            int moved = sliceSelected;
            editSlices ([&] (model::SampleSetup& s)
            {
                moved = session::setSliceBounds (s, sliceSelected, role == KnobRole::Start ? juce::jmin (value, slice.end) : slice.start,
                                                 role == KnobRole::End ? value : slice.end);
            }, mergeId);
            sliceSelected = moved;
        }
        else if (role == KnobRole::Loop)
            editSlices ([&] (model::SampleSetup& s) { session::setSliceLoop (s, sliceSelected, value); }, mergeId);
    }

    // L'écran de l'éditeur : remplace les réglages de la page par ceux de la page de l'éditeur de sample.
    void DecaTrackEditor::fillSliceScreen (ui::ScreenInfo& info) const
    {
        model::MachineType machine;
        int slot = -1;

        if (! sliceEditor || ! sliceTarget (machine, slot))
            return;

        const auto setup = session::withFreeSlices (project.sampleSetup (machine, slot));
        const bool selected = sliceSelected >= 0 && sliceSelected < (int) setup.points.size();
        const auto slice = selected ? setup.points[(size_t) sliceSelected] : model::Slice {};
        const char* const names[] = { "MARK", "STRT", "END", "LOOP", "SLC", "ZOOM", "LVL", "ROW", "FROM", "TO" };

        for (int k = 0; k < ui::kNumParams; ++k)
        {
            const auto role = knobRole (samplePage, k);
            const bool trim = samplePage == SamplePage::Trim;
            info.paramNames[(size_t) k] = role == KnobRole::None ? "" : names[static_cast<int> (role) - 1];
            const bool slicePart = role == KnobRole::Start || role == KnobRole::End || role == KnobRole::Loop;
            info.active[(size_t) k] = role == KnobRole::None ? false
                                      : slicePart ? (trim || selected)
                                      : role == KnobRole::Select ? ! setup.points.empty() : true;
            info.locked[(size_t) k] = false;
            info.knobs[(size_t) k] = sliceKnobValue (k);
            info.paramValues[(size_t) k] = "-";

            switch (role)
            {
                case KnobRole::Mark: info.paramValues[(size_t) k] = fraction (sliceMarker); break;
                case KnobRole::Zoom: info.paramValues[(size_t) k] = "x" + juce::String (sliceZoom, sliceZoom < 10.0f ? 1 : 0); break;
                case KnobRole::From: info.paramValues[(size_t) k] = fraction (editFrom); break;
                case KnobRole::To:   info.paramValues[(size_t) k] = fraction (editTo); break;
                case KnobRole::Row:  info.paramValues[(size_t) k] = juce::String (sampleRow + 1); break;
                case KnobRole::Level: info.paramValues[(size_t) k] = attrText (sampleRow, project.sampleSetup (machine, slot)); break;
                case KnobRole::Start:
                    if (trim) info.paramValues[(size_t) k] = fraction (setup.trimStart); else if (selected) info.paramValues[(size_t) k] = fraction (slice.start);
                    break;
                case KnobRole::End:
                    if (trim) info.paramValues[(size_t) k] = fraction (setup.trimEnd); else if (selected) info.paramValues[(size_t) k] = fraction (slice.end);
                    break;
                case KnobRole::Loop:
                    if (trim) info.paramValues[(size_t) k] = setup.loopPoint < 0.0f ? juce::String ("--") : fraction (setup.loopPoint);
                    else if (selected) info.paramValues[(size_t) k] = slice.loop < 0.0f ? juce::String ("OFF") : fraction (slice.loop);
                    break;
                case KnobRole::Select:
                    if (selected) info.paramValues[(size_t) k] = juce::String (sliceSelected + 1);
                    break;
                default: break;
            }
        }

        info.sliceEdit = true;
        info.start = 0.0f;
        info.length = 1.0f;
        info.slice = samplePage == SamplePage::Slice ? sliceSelected : -1;
        info.marker = sliceMarker;
        info.loopMark = samplePage == SamplePage::Slice && selected ? slice.loop : -1.0f;
        info.sliceZones.clear();

        if (samplePage == SamplePage::Slice)
            for (const auto& s : setup.points)
                info.sliceZones.emplace_back (s.start, s.end);

        info.trimStart = setup.trimStart;
        info.trimEnd = setup.trimEnd;
        info.trimLoop = setup.loopPoint;
        info.selFrom = samplePage == SamplePage::Edit ? editFrom : -1.0f;
        info.selTo = samplePage == SamplePage::Edit ? editTo : -1.0f;

        info.prompt = "SL " + (selected ? juce::String (sliceSelected + 1) : juce::String ("-")) + "/"
                      + juce::String ((int) setup.points.size())
                      + (selected && slice.reverse ? " REVERSED" : "")
                      + (selected && slice.gain != 1.0f ? " x" + juce::String (slice.gain, 1) : juce::String());
        fillSliceZoom (info);
    }
}
