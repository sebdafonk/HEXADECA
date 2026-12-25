#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <decatrack/core/session/SliceEditing.h>

#include <cmath>

// Éditeur de slices (touche SLICE du haut) : sur l'écran, la forme d'onde du sample de la piste, un
// repère et les slices. Encodeurs : A repère, B début, C fin, D point de boucle, E slice, F zoom. Les
// touches de pas jouent les slices. Menu (YES ou clic droit sur l'écran) : EditorSliceMenu.cpp.
namespace decatrack
{
    bool DecaTrackEditor::sliceTarget (model::MachineType& machine, int& slot) const
    {
        machine = sound (selectedTrack).machine;
        slot = currentSlot();
        const bool streamed = machine == model::MachineType::Static;

        return (machine == model::MachineType::Flex || streamed) && model::isValidFlexSlot (slot)
               && ! (streamed ? project.staticSample (slot) : project.flexSample (slot)).empty();
    }

    void DecaTrackEditor::toggleSliceEditor()
    {
        model::MachineType machine;
        int slot = -1;
        closeBrowser();

        if (sliceEditor)
        {
            setStepMode (StepMode::Trig);
            return;
        }

        lockStep = -1; // l'éditeur règle le sample, pas un pas

        if (! sliceTarget (machine, slot))
        {
            showMessage ("NO SAMPLE");
            return;
        }

        if (stepMode != StepMode::Slice)
            setStepMode (StepMode::Slice);

        sliceEditor = true;
        // Page TRIM à l'ouverture ; un sample découpé ouvre sur SLICE, seule page qui montre les slices.
        samplePage = project.sampleSetup (machine, slot).hasSlices() ? SamplePage::Slice : SamplePage::Trim;
        sampleRow = 0;
        sampleScroll = 0;
        sampleSub = 0;
        sliceMarker = 0.0f;
        sliceZoom = 1.0f; // chaque ouverture montre le sample entier
        sliceView = 0.0f;
        selectSlice (0);
        showMessage ({});
    }

    void DecaTrackEditor::selectSlice (int index)
    {
        model::MachineType machine;
        int slot = -1;

        if (! sliceTarget (machine, slot))
            return;

        const auto setup = session::withFreeSlices (project.sampleSetup (machine, slot));
        sliceSelected = index >= 0 && index < (int) setup.points.size() ? index : -1;

        if (sliceSelected >= 0)
            sliceMarker = setup.points[(size_t) sliceSelected].start;
    }

    void DecaTrackEditor::moveSliceMarker (float position)
    {
        model::MachineType machine;
        int slot = -1;

        if (! sliceTarget (machine, slot))
            return;

        sliceMarker = juce::jlimit (0.0f, 1.0f, position);
        sliceSelected = session::sliceAt (project.sampleSetup (machine, slot), sliceMarker);
        followSliceMarker();
    }

    void DecaTrackEditor::editSlices (const std::function<void (model::SampleSetup&)>& change, std::uint64_t mergeId)
    {
        model::MachineType machine;
        int slot = -1;

        if (! sliceTarget (machine, slot))
            return;

        auto setup = project.sampleSetup (machine, slot);
        change (setup);

        if (setup == project.sampleSetup (machine, slot))
            return;

        processor.editProject ("Slices slot " + std::to_string (slot + 1),
                               [&] (model::Project& p) { p.setSampleSetup (machine, slot, setup); }, mergeId);
        refreshProject();
        sliceSelected = juce::jmin (sliceSelected, project.sampleSetup (machine, slot).slices - 1);
    }
}
