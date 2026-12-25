#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <decatrack/core/control/PadModes.h>
#include <decatrack/core/session/LockEditing.h>
#include <decatrack/core/session/SlotEditing.h>

// Modes CHROM, SLICE et SLOT (EditorSlots.cpp) des touches de pas : elles jouent la piste choisie tant qu'elles restent
// enfoncées (CHROM : en demi-tons autour de la hauteur de la part ; SLICE : slices du sample). Avec un pas
// sélectionné, le pad verrouille aussi ce qu'il joue sur ce pas : hauteur, slice ou sample.
namespace decatrack
{
    namespace
    {
        // Première touche : de -24 à +24 demi-tons (16 pads).
        constexpr int kMinOctave = -2, kMaxOctave = 2;
        constexpr int kMaxSemitones = kMaxOctave * 12 + ui::kNumSteps - 1;

        juce::String signedText (int value) { return (value > 0 ? "+" : "") + juce::String (value); }

        int pageCount (int slices, int size) { return juce::jmax (1, (slices + size - 1) / size); }
    }

    int DecaTrackEditor::slicePageShown() const
    {
        const auto& s = sound (selectedTrack);
        return juce::jmin (slicePage, pageCount (project.sampleSetup (s.machine, currentSlot()).slices, padPageSize()) - 1);
    }

    void DecaTrackEditor::pressPlayKey (int key)
    {
        releasePlayedKey();

        if (stepMode == StepMode::SlotPads)
        {
            pressSlotPad (key);
            return;
        }

        const auto& s = sound (selectedTrack);
        const int slot = currentSlot(); // verrou de sample du pas sélectionné compris
        const bool flex = s.machine == model::MachineType::Flex && model::isValidFlexSlot (slot);
        const bool streamed = s.machine == model::MachineType::Static && model::isValidStaticSlot (slot);
        const auto kind = flex ? sample::SlotKind::Flex : sample::SlotKind::Static;

        if (! (flex || streamed) || processor.getEngine().sampleStatus (kind, slot).state != sample::SlotState::Ready)
        {
            showMessage ("NO SAMPLE");
            return;
        }

        int semitones = 0;
        int slice = 0;
        int velocity = 0;
        int retrig = 0;
        const bool locks = lockStep >= 0 && recOn() && ! (noteRecord && playing); // en jouant : le pas joué
        const auto name = "T" + juce::String (selectedTrack + 1);

        if (stepMode == StepMode::Chrom)
        {
            semitones = chromSemitones (key);

            if (semitones > kMaxSemitones)
                return;

            if (locks)
                lockPadOnSteps (StepMode::Chrom, semitones);
            else
                showMessage (name + " " + signedText (semitones) + " semitones");
        }
        else if (stepMode == StepMode::Velocities || stepMode == StepMode::Retrigs)
        {
            if (key >= control::kNumPadRates)
                return;

            if (stepMode == StepMode::Velocities)
                velocity = control::padVelocity (key);
            else
                retrig = control::kPadRetrigRates[(size_t) key];

            if (locks)
                lockPadOnSteps (stepMode, velocity + retrig);
            else
                showMessage (name + (velocity > 0 ? " VEL " + juce::String (velocity) : " RTRG 1/" + juce::String (retrig)));
        }
        else
        {
            const int slices = project.sampleSetup (s.machine, slot).slices;

            if (! project.sampleSetup (s.machine, slot).hasSlices())
            {
                showMessage ("SLCS : SRC tab");
                return;
            }

            slice = slicePageShown() * padPageSize() + key + 1;

            if (slice > slices)
                return;

            if (locks)
                lockPadOnSteps (StepMode::Slice, slice);
            else
                showMessage ("SLICE " + juce::String (slice));
        }

        if (sliceEditor && slice > 0)
            selectSlice (slice - 1);

        playedKey = key;
        playedTrack = selectedTrack;
        publishKeyboard(); // piste armée à jour avant la note
        processor.getEngine().playNote (playedTrack, semitones, slice, slot + 1,
                                        stepMode == StepMode::Slice ? render::KeyboardAction::Slice
                                                                    : render::KeyboardAction::Chrom,
                                        velocity, retrig);
    }

    // Pad TRIG : la piste avec le son de sa part, sans changer la piste choisie ni verrouiller de pas.
    void DecaTrackEditor::pressTrigPad (int track, bool quiet)
    {
        releasePlayedKey();

        const auto& s = sound (track);
        const bool streamed = s.machine == model::MachineType::Static;
        const bool recorded = ! streamed && isRecorderSlot (s.sampleSlot); // pas de fichier à attendre
        const bool valid = streamed ? model::isValidStaticSlot (s.sampleSlot) : model::isValidFlexSlot (s.sampleSlot);
        const auto kind = streamed ? sample::SlotKind::Static : sample::SlotKind::Flex;

        if (model::isLiveMachine (s.machine) || project.isMaster (track))
        {
            if (! quiet)
                showMessage ("T" + juce::String (track + 1) + " : this track plays no notes");

            return;
        }

        if (! recorded && (! valid || processor.getEngine().sampleState (kind, s.sampleSlot) != sample::SlotState::Ready))
        {
            if (! quiet)
                showMessage ("T" + juce::String (track + 1) + " : NO SAMPLE");

            return;
        }

        playedKey = track;
        playedTrack = track;
        publishKeyboard(); // piste armée à jour avant la note
        processor.getEngine().playNote (track, 0, 0, 0, render::KeyboardAction::Chrom); // REC : écrit le pas
    }

    void DecaTrackEditor::trigPadLook (int track, ui::KeyLook& look) const
    {
        const bool held = track == playedKey && track == playedTrack;
        look.pressed = held;
        look.light = held ? ui::colours::accent : ui::colours::teal;
        look.dim = model::isLiveMachine (sound (track).machine) || project.isMaster (track);
        look.glow = held && ! look.dim ? 1.0f : (look.dim ? 0.0f : 0.35f);
    }

    // Le pas sélectionné (et les autres, Ctrl + clic droit) joue ce que le pad vient de jouer ; un pas vide
    // ou Lock reçoit un trig. value : demi-tons (CHROM), numéro de slice (SLICE), slot 0.. (SLOT).
    void DecaTrackEditor::lockPadOnSteps (StepMode mode, int value)
    {
        const int track = selectedTrack;
        const int step = lockStep;

        if (step < 0 || ! recOn())
            return;

        stepHolds.markLocked();
        const auto ref = editRef();
        const auto steps = selectedSteps();
        const auto where = " T" + std::to_string (track + 1) + " P" + std::to_string (step + 1);
        const auto pitch = model::clampParam (model::ParamId::Pitch,
                                              sound (track).param (model::ParamId::Pitch) + static_cast<float> (value));
        const auto name = mode == StepMode::Chrom        ? "Pitch"
                          : mode == StepMode::Slice      ? "Slice"
                          : mode == StepMode::Velocities ? "Velocity"
                          : mode == StepMode::Retrigs    ? "Retrig"
                                                         : "Sample";
        const float volume = static_cast<float> (value) / 127.0f; // VELOCITIES

        // RETRIGS : un intervalle de 1/value de ronde, en pas de la piste ; les reprises remplissent un temps.
        const double interval = mode == StepMode::Retrigs ? 4.0 / value / pattern().trackStepPpq (track) : 0.0;
        const auto count = static_cast<float> (juce::jlimit (1, 64, interval > 0.0 ? (int) (1.0 / pattern().trackStepPpq (track) / interval) - 1 : 1));
        const auto time = model::clampParam (model::ParamId::RetrigTime, static_cast<float> (interval));

        processor.editProject (name + where, [&] (model::Project& p)
        {
            forEachStep (steps, [&] (int s)
            {
                p.editPattern (ref.bank, ref.pattern).step (track, s).trig = model::TrigType::Sample;

                if (mode == StepMode::Chrom)
                    session::setStepLock (p, ref, track, s, model::ParamId::Pitch, pitch);
                else if (mode == StepMode::Slice)
                    session::setStepLock (p, ref, track, s, model::ParamId::Slice, static_cast<float> (value));
                else if (mode == StepMode::Velocities)
                    session::setStepLock (p, ref, track, s, model::ParamId::Volume, volume);
                else if (mode == StepMode::Retrigs)
                {
                    session::setStepLock (p, ref, track, s, model::ParamId::RetrigCount, count);
                    session::setStepLock (p, ref, track, s, model::ParamId::RetrigTime, time);
                }
                else
                    session::setSampleLock (p, ref, track, s, value);
            });
        });
        refreshProject();

        const auto prefix = "P" + juce::String (step + 1) + " ";

        if (mode == StepMode::Chrom)
            showMessage (prefix + "PTCH " + signedText (juce::roundToInt (pitch)));
        else if (mode == StepMode::Slice)
            showMessage (prefix + "SLICE " + juce::String (value));
        else if (mode == StepMode::Velocities)
            showMessage (prefix + "VEL " + juce::String (value));
        else if (mode == StepMode::Retrigs)
            showMessage (prefix + "RTRG 1/" + juce::String (value));
        else
            showMessage (prefix + "SLOT " + juce::String (value + 1).paddedLeft ('0', 3));
    }

    void DecaTrackEditor::releasePlayedKey()
    {
        if (playedKey < 0)
            return;

        processor.getEngine().releaseNote (playedTrack);
        playedKey = -1;
    }

    void DecaTrackEditor::shiftOctave (int delta)
    {
        octave = juce::jlimit (kMinOctave, kMaxOctave, octave + delta);
        showMessage ("CHROM " + signedText (chromSemitones (0)) + " .. "
                     + signedText (juce::jmin (chromSemitones (padPageSize() - 1), kMaxSemitones)));
    }

    void DecaTrackEditor::cycleOctave()
    {
        shiftOctave (octave >= kMaxOctave ? kMinOctave - kMaxOctave : 1);
    }

    void DecaTrackEditor::stepSlicePage()
    {
        const auto& s = sound (selectedTrack);
        const int slices = project.sampleSetup (s.machine, currentSlot()).slices;
        slicePage = (slicePageShown() + 1) % pageCount (slices, padPageSize());

        const int first = slicePage * padPageSize() + 1;
        showMessage (slices < 1 ? juce::String ("SLCS : SRC tab")
                                : "SLICES " + juce::String (first) + "-" + juce::String (juce::jmin (first + padPageSize() - 1, slices)));
    }

    void DecaTrackEditor::playKeyLook (int key, ui::KeyLook& look, juce::String& label) const
    {
        const bool held = key == playedKey && playedTrack == selectedTrack;
        look.pressed = held;
        look.light = held ? ui::colours::accent : ui::colours::teal;

        if (stepMode == StepMode::SlotPads || stepMode == StepMode::Slots)
        {
            slotPadLook (key, look, label);
            return;
        }

        if (stepMode == StepMode::Chrom)
        {
            const int semitones = chromSemitones (key);
            label = signedText (semitones);
            look.dim = semitones > kMaxSemitones;
            look.glow = look.dim ? 0.0f : (held ? 1.0f : ((semitones - (trackScale() > 0 ? trackRoot() : 0)) % 12 == 0 ? 0.8f : 0.15f)); // octaves de la tonique repérées

            // Hauteur verrouillée sur le pas sélectionné.
            if (! look.dim && lockStep >= 0 && session::isLocked (project, editRef(), selectedTrack, lockStep, model::ParamId::Pitch))
            {
                const auto locked = session::stepParamValue (project, editRef(), selectedTrack, lockStep, model::ParamId::Pitch);

                if (juce::roundToInt (locked - sound (selectedTrack).param (model::ParamId::Pitch)) == semitones)
                {
                    look.light = ui::colours::accent;
                    look.glow = 1.0f;
                    look.selected = true;
                }
            }

            return;
        }

        if (stepMode == StepMode::Velocities || stepMode == StepMode::Retrigs)
        {
            if (key >= control::kNumPadRates)
            {
                look.dim = true;
                label = {};
                return;
            }

            const bool velocities = stepMode == StepMode::Velocities;
            const int rate = control::kPadRetrigRates[(size_t) key];
            label = velocities ? juce::String (control::padVelocity (key)) : "1/" + juce::String (rate);
            look.glow = held ? 1.0f : 0.35f;

            // Valeur verrouillée sur le pas sélectionné.
            const auto id = velocities ? model::ParamId::Volume : model::ParamId::RetrigTime;

            if (lockStep >= 0 && session::isLocked (project, editRef(), selectedTrack, lockStep, id))
            {
                const auto wanted = velocities ? static_cast<double> (control::padVelocity (key)) / 127.0
                                               : 4.0 / rate / pattern().trackStepPpq (selectedTrack);

                if (std::abs (session::stepParamValue (project, editRef(), selectedTrack, lockStep, id) - wanted) < 0.002)
                {
                    look.light = ui::colours::accent;
                    look.glow = 1.0f;
                    look.selected = true;
                }
            }

            return;
        }

        const auto& s = sound (selectedTrack);
        const int slices = project.sampleSetup (s.machine, currentSlot()).slices;
        const int number = slicePageShown() * padPageSize() + key + 1;
        label = juce::String (number);
        look.dim = ! project.sampleSetup (s.machine, currentSlot()).hasSlices() || number > slices;
        look.glow = look.dim ? 0.0f : (held ? 1.0f : 0.35f);

        // Slice verrouillée sur le pas sélectionné.
        if (! look.dim && lockStep >= 0 && session::isLocked (project, editRef(), selectedTrack, lockStep, model::ParamId::Slice))
        {
            const auto locked = session::stepParamValue (project, editRef(), selectedTrack, lockStep, model::ParamId::Slice);

            if (model::sliceIndex (project.sampleSetup (s.machine, currentSlot()), locked) == number - 1)
            {
                look.light = ui::colours::accent;
                look.glow = 1.0f;
                look.selected = true;
            }
        }
    }
}
