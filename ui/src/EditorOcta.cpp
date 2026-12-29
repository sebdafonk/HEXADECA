#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "hardware/HardwareView.h"

#include <decatrack/core/model/OctaMode.h>
#include <decatrack/core/session/BankEditing.h>

// Mode « Octatrack behaviour » : la case du menu du projet, les refus et « GO TO TRACK ».
// Ce qu'on en voit (voyant, cadre, liste, choix de machine) : hardware/HardwareOcta.cpp.
namespace decatrack
{
    void DecaTrackEditor::toggleOctaMode()
    {
        const bool on = ! project.octatrack;
        processor.editProject ("Octatrack behaviour", [on] (model::Project& p) { model::setOctaMode (p, on); });
        refreshProject();
        refreshSample();
        syncFx1Page(); // FX1 devient CTRL1 sur une piste passée en MIDI, et inversement
        showMessage (on ? "OCTATRACK MODE ON" : "OCTATRACK MODE OFF");

        if (on)
            hardwareView->showOctaListIfNeeded();
    }

    bool DecaTrackEditor::refuseMachine (int track, model::MachineType machine)
    {
        if (project.allowsMachine (track, machine))
            return false;

        showMessage (session::lockedMessage (track));
        return true;
    }

    bool DecaTrackEditor::refuseContent (int blocked, const juce::String& what)
    {
        if (blocked < 0)
            return false;

        showMessage (what + " (T" + juce::String (blocked + 1) + ") - " + session::lockedMessage (blocked));
        return true;
    }

    // Une case du choix de machine (mode Octatrack).
    void DecaTrackEditor::chooseMachine (model::MachineType machine)
    {
        const int track = selectedTrack;

        if (sound (track).machine == machine || refuseMachine (track, machine))
            return;

        const auto ref = editRef();
        processor.editProject ("Machine T" + std::to_string (track + 1), [&] (model::Project& p)
        {
            session::setTrackMachine (p, ref, track, machine);
        });
        refreshProject();
        refreshSample();
        syncFx1Page();
    }

    // La piste d'une ligne de la liste : un pattern de sa bank qui joue sa part, puis sa page SETUP.
    void DecaTrackEditor::goToViolation (const session::OctaViolation& violation)
    {
        const auto uses = [this, &violation] (int p)
        { return project.pattern (violation.bank, p).partIndex == violation.part; };

        int found = -1;
        const auto shown = editRef();

        if (shown.bank == violation.bank && uses (shown.pattern))
            found = shown.pattern;

        for (int p = 0; found < 0 && p < model::kPatternsPerBank; ++p) // d'abord un pattern écrit
            if (uses (p) && session::patternHasTrigs (project, model::patternId (violation.bank, p)))
                found = p;

        for (int p = 0; found < 0 && p < model::kPatternsPerBank; ++p)
            if (uses (p))
                found = p;

        if (found < 0)
        {
            showMessage ("NO PATTERN PLAYS BANK " + juce::String (session::bankName (violation.bank)) + " PART "
                         + juce::String (violation.part + 1) + " : choose it with PART");
            return;
        }

        if (stepMode != StepMode::Trig)
            setStepMode (StepMode::Trig);

        if (model::patternId (violation.bank, found) != shownPattern)
            choosePattern (model::patternId (violation.bank, found));

        pressTrack (violation.track, false);
        page = session::kSrcSetupPage; // MACH : encodeur E
        repaint();
    }
}
