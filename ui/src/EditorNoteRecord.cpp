#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <decatrack/core/session/NoteRecording.h>
#include <decatrack/core/session/PatternEditing.h>

// REC. Façade : la touche ronde fait des pads des pas (comme l'enregistrement en grille d'un séquenceur
// matériel). En jouant : les notes sont écrites sur les pas de la piste choisie (overdub) ; le moteur
// choisit le pas de chaque note, ici elle est écrite dans le projet. Les deux s'excluent sur la façade.
// REC éteint (ni l'un ni l'autre) : rien ne crée ni ne verrouille de pas, les pads jouent seulement.
namespace decatrack
{
    void DecaTrackEditor::deselectSteps()
    {
        lockStep = -1;
        moreSteps = 0;
        refreshSample(); // le verrou de sample du pas changeait le sample montré
    }

    void DecaTrackEditor::showRecOff()
    {
        showMessage ("REC OFF : press the round key (Shift+R)");
    }

    std::uint64_t DecaTrackEditor::lockableSteps (std::uint64_t steps) const
    {
        if (recOn())
            return steps;

        const auto ref = editRef();
        std::uint64_t kept = 0;
        forEachStep (steps, [&] (int s)
        {
            if (session::hasTrig (project, ref, selectedTrack, s))
                kept |= std::uint64_t { 1 } << s;
        });
        return kept;
    }

    void DecaTrackEditor::toggleGridRecord()
    {
        if (noteRecord) // la touche ronde arrête d'abord l'enregistrement en jouant
        {
            toggleNoteRecord();
            return;
        }

        releasePlayedKey();
        gridRecord = ! gridRecord;

        if (! gridRecord)
            deselectSteps(); // sans les pas à l'écran, pas de sélection cachée

        showMessage (gridRecord ? "GRID REC : pads enter steps" : "REC OFF");
    }

    void DecaTrackEditor::toggleNoteRecord()
    {
        noteRecord = ! noteRecord;

        if (noteRecord) // les pads jouent
        {
            gridRecord = false;
            deselectSteps();
        }
        else
        {
            gridRecord = false; // couper l'enregistrement coupe REC
        }

        if (noteRecord)
        {
            for (render::RecordedNote stale; processor.getEngine().popRecordedNote (stale);) {}
            ++noteRecordMerge;
        }

        publishKeyboard(); // le moteur arme ou désarme tout de suite
        showMessage (noteRecord ? noteRecordPrompt() : juce::String ("REC OFF"));
    }

    bool DecaTrackEditor::handleRecordKey (const juce::KeyPress& key)
    {
        const auto mods = key.getModifiers();

        if (handlePanelRecKey (key))
            return true;

        // Maj + R passe avant les touches des pas (R seul reste le pas 4).
        if (! mods.isShiftDown() || mods.isCommandDown() || mods.isCtrlDown() || mods.isAltDown()
            || (key.getKeyCode() != 'R' && key.getKeyCode() != 'r'))
            return false;

        const int letter = *control::stepOfKey ('R');

        if (noteRecordKeyDown || heldKeys.held (letter)) // répétition, ou R déjà tenu comme pas
            return true;

        noteRecordKeyDown = true;
        const int step = stepPage * ui::kNumSteps + letter;

        // Sous REC, Maj + R tenu verrouille aussi son pas : la bascule attend le relâchement.
        if (lettersHoldSteps() && step < trackLength())
        {
            heldKeys.press (letter);
            holdLetter (letter, step, false, true);
        }
        else
        {
            toggleNoteRecord();
        }

        return true;
    }

    // C = touche ronde (façade seulement), V B N = REC1..3 dans la grille et la façade (Maj : comme Maj + clic).
// Lettres écrites sur les touches de la façade.
    bool DecaTrackEditor::handlePanelRecKey (const juce::KeyPress& key)
    {
        const auto mods = key.getModifiers();

        if (mods.isCommandDown() || mods.isCtrlDown() || mods.isAltDown())
            return false;

        for (int i = 0; i < kNumPanelRecKeys; ++i)
        {
            if (juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) key.getKeyCode()) != (juce::juce_wchar) kPanelRecKeys[i]
                || (i == 0 && mods.isShiftDown()))
                continue;

            if ((panelRecKeysDown & (1u << i)) != 0)
                return true; // répétition automatique

            panelRecKeysDown |= 1u << i;

            if (i == 0)
                toggleGridRecord();
            else
                pressRecKey (i == 1 ? live::LooperCommand::Record : i == 2 ? live::LooperCommand::Stop : live::LooperCommand::Clear,
                             mods.isShiftDown());

            return true;
        }

        return false;
    }

    // Relâchement (all : la fenêtre perd le clavier). REC1 a un effet au relâchement (mode HOLD).
    void DecaTrackEditor::releasePanelRecKeys (bool all)
    {
        for (int i = 0; i < kNumPanelRecKeys; ++i)
            if ((panelRecKeysDown & (1u << i)) != 0 && (all || ! juce::KeyPress::isKeyCurrentlyDown (kPanelRecKeys[i])))
            {
                panelRecKeysDown &= ~(1u << i);

                if (i == 1)
                    releaseRecKey();
            }
    }

    void DecaTrackEditor::takeRecordedNotes()
    {
        for (render::RecordedNote note; processor.getEngine().popRecordedNote (note);)
        {
            if (noteRecordQuantize)
                note.microTiming = 0;

            const auto track = "T" + juce::String (note.track + 1);
            const bool midiInput = project.trackMidiInput (note.track);

            const bool changed = processor.editProject ("Record " + track.toStdString(),
                [&] (model::Project& p) { session::applyRecordedNote (p, note); }, noteRecordMerge);

            refreshProject();

            if (! changed || note.kind != render::RecordedNote::Kind::Note)
                continue;

            showMessage (midiInput ? "REC " + track + " : MIDI IN off, the steps play"
                                   : "REC " + track + " P" + juce::String (note.step + 1));
        }
    }

    juce::String DecaTrackEditor::noteRecordPrompt() const
    {
        if (! noteRecord)
            return {};

        const auto track = "T" + juce::String (selectedTrack + 1);
        const auto machine = sound (selectedTrack).machine;

        if (model::isLiveMachine (machine) || project.isMaster (selectedTrack))
            return "REC " + track + " : this track plays no notes";

        const int automatic = processor.autoChannel();
        const auto channel = juce::String (project.trackMidiChannel (selectedTrack))
                             + (automatic > 0 ? " / AUTO " + juce::String (automatic) : juce::String());
        const char* mode = stepMode == StepMode::Chrom      ? " CHROM"
                           : stepMode == StepMode::Slice    ? " SLICE"
                           : stepMode == StepMode::SlotPads ? " SLOT"
                           : stepMode == StepMode::Velocities ? " VEL"
                           : stepMode == StepMode::Retrigs    ? " RTRG"
                                                            : "";
        return "REC " + track + mode + " (CH " + channel + ")" + (noteRecordQuantize ? "" : " UNQUANTIZED")
               + (playing ? " : recording" : " : press Play");
    }

    void DecaTrackEditor::showNoteRecordMenu (juce::Rectangle<float> boxBounds)
    {
        juce::PopupMenu menu;
        menu.addSectionHeader ("Live recording (Shift+R)");
        // Cochée : au pas. Décochée : au micro-pas, 1/24 de pas (1/384 de ronde à l'échelle 1x).
        menu.addItem (1, "Quantize live rec", true, noteRecordQuantize);

        menu.addItem (2, "Live recording", true, noteRecord);

        const auto area = localAreaToGlobal (ui::toWindow (boxBounds, scale).toNearestInt());
        juce::Component::SafePointer<DecaTrackEditor> safe (this);

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (area).withParentComponent (this),
                            [safe] (int item)
        {
            if (safe == nullptr || item == 0)
                return;

            if (item == 2)
            {
                safe->toggleNoteRecord();
                safe->repaint();
                return;
            }

            safe->noteRecordQuantize = ! safe->noteRecordQuantize;
            safe->processor.getSettings().setRecordQuantize (safe->noteRecordQuantize);
            safe->showMessage (safe->noteRecordQuantize ? "REC QUANTIZE ON" : "REC UNQUANTIZED");
        });
    }
}
