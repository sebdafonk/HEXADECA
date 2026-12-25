#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <decatrack/core/session/PatternEditing.h>
#include <decatrack/core/session/TrigEditing.h>

// Lettres AZERTY des pads tenues. Sous REC, une lettre désigne un pas ; avec Maj, ce pas est sélectionné tant
// que la lettre est tenue (comme au clic droit) : les encodeurs, SLIDE, FREEZE et les notes le verrouillent.
// Une lettre seule sur un pas occupé ne retire son trig qu'au relâchement : Maj peut encore arriver.
namespace decatrack
{
    bool DecaTrackEditor::lettersHoldSteps() const
    {
        // Pas sélectionné en CHROM, SLICE ou SLOT : les lettres sont les notes jouées pour lui.
        return recOn() && ! chaining() && ! picking() && ! inSceneMode() && ! delayControl()
               && ! (lockStep >= 0 && inPlayMode() && ! holdingLock);
    }

    void DecaTrackEditor::holdLetter (int key, int step, bool removeOnRelease, bool togglesRec)
    {
        holdTrack = selectedTrack;
        holdPattern = shownPattern;
        stepHolds.press (key, step, removeOnRelease, togglesRec);
        syncHeldLock();
    }

    void DecaTrackEditor::pressLetter (int key, bool shift)
    {
        const int step = stepPage * ui::kNumSteps + key;
        const bool holds = lettersHoldSteps() && step < trackLength();

        if (holds && shift) // ni trig ni longueur : le pas attend un encodeur
        {
            holdLetter (key, step, false, false);
            return;
        }

        // La lettre poserait ou enlèverait un trig (grille : CHROM, SLICE et SLOT jouent ; SLOTS : la liste).
        const bool edits = holds && ! playsPads() && stepMode != StepMode::Slots;
        const bool occupied = edits && (stepMode == StepMode::Record
                                            ? session::hasRecordTrig (project, editRef(), selectedTrack, step)
                                            : session::hasTrig (project, editRef(), selectedTrack, step));

        if (occupied)
        {
            holdLetter (key, step, true, false);
            return;
        }

        pressStep (key, shift);

        if (holds)
            holdLetter (key, step, false, false);
    }

    void DecaTrackEditor::releaseLetter (int key)
    {
        const auto release = stepHolds.release (key);

        if (release.step < 0)
            return;

        if (release.remove && holdTrack == selectedTrack && holdPattern == shownPattern)
        {
            if (stepMode == StepMode::Record)
                toggleRecordStep (release.step);
            else
            {
                const auto ref = editRef();
                const int track = selectedTrack;
                processor.editProject ("Trig T" + std::to_string (track + 1), [&] (model::Project& p)
                {
                    if (session::hasTrig (p, ref, track, release.step))
                        session::toggleTrig (p, ref, track, release.step);
                });
                refreshProject();
            }
        }

        if (stepHolds.steps() == 0)
            endHeldLock();
        else
            syncHeldLock();

        if (release.toggleRec) // Maj + R relâché sans avoir rien verrouillé
            toggleNoteRecord();
    }

    void DecaTrackEditor::syncHeldLock()
    {
        const auto steps = stepHolds.steps();

        if (! holdingLock)
        {
            if (steps == 0 || ! lettersHoldSteps() || ! juce::ModifierKeys::getCurrentModifiersRealtime().isShiftDown())
                return;

            holdingLock = true;
            heldFromStep = lockStep;
            heldFromMore = moreSteps;
            stepHolds.keepTrigs();
        }

        if (steps == 0 || holdTrack != selectedTrack)
        {
            endHeldLock();
            return;
        }

        int first = 0;

        while ((steps >> first & 1u) == 0)
            ++first;

        const auto others = steps & ~(std::uint64_t { 1 } << first);

        if (lockStep == first && moreSteps == others)
            return;

        lockStep = first;
        moreSteps = others;
        refreshSample(); // un verrou de sample change le sample montré
        repaint();
    }

    void DecaTrackEditor::endHeldLock()
    {
        if (! holdingLock)
            return;

        holdingLock = false;
        lockStep = heldFromStep;
        moreSteps = heldFromMore;
        endedGesture = heldGesture;
        heldGesture = 0;
        validateLockStep();
        refreshSample();
        repaint();
    }

    void DecaTrackEditor::cancelStepHolds()
    {
        stepHolds.cancel();
        endHeldLock();
    }

    void DecaTrackEditor::beginKnobGesture()
    {
        endedGesture = 0;
        syncHeldLock();
    }
}
