#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <decatrack/core/fx/FxKnobs.h>
#include <decatrack/core/session/ControlMapping.h>
#include <decatrack/core/session/FxMapping.h>
#include <decatrack/core/session/LockEditing.h>
#include <decatrack/core/session/PatternEditing.h>
#include <decatrack/core/session/TransientSlices.h>
#include <decatrack/core/sample/AudioFileFormat.h>
#include <decatrack/core/sample/ByteSource.h>

namespace decatrack
{
    namespace
    {
        std::string trackLabel (const char* what, int track) { return std::string (what) + " T" + std::to_string (track + 1); }

        std::string lockLabel (const char* what, int track, int step)
        {
            return trackLabel (what, track) + " P" + std::to_string (step + 1);
        }
    }

    // Garder le dernier fichier : tourner l'encodeur TRES ou zoomer ne relit pas le fichier à chaque cran.
    const render::MultiChannelBuffer* decodedSampleFile (const std::string& path, double& sampleRate)
    {
        static std::string cachedPath;
        static render::MultiChannelBuffer cachedAudio;
        static double cachedRate = 0.0;
        static bool cachedValid = false;

        if (path != cachedPath)
        {
            sample::FileByteSource source (session::pathFromUtf8 (path));
            cachedValid = false;

            if (source.isOpen())
            {
                const auto info = sample::decodeAudioFile (source, cachedAudio);
                cachedRate = info.sampleRate;
                cachedValid = info.valid;
            }

            cachedPath = path;
        }

        sampleRate = cachedRate;
        return cachedValid ? &cachedAudio : nullptr;
    }

    // ---- P-locks : un pas sélectionné par clic droit, les encodeurs A..F le verrouillent ---------

    std::optional<model::ParamId> DecaTrackEditor::knobParam (int knob) const
    {
        const int shown = shownPage();

        if (knob == ui::kKnobSend)
            return extraParam (shown);

        return session::pageParam (shown, knob - ui::kKnobFirstParam);
    }

    std::optional<model::ParamId> DecaTrackEditor::extraParam (int shown) const
    {
        if (shown == session::kAmpFilterPage)
            return model::ParamId::FilterHighCut;

        if (shown != session::kFx1Page && shown != session::kFx1Page + 1)
            return std::nullopt;

        const auto type = fx::fxTypeFromValue (paramValue (model::fxTypeParam (shown - session::kFx1Page), shown));

        if (type == fx::FxType::Delay)
            return model::ParamId::DelaySend;

        return type == fx::FxType::Reverb ? std::optional<model::ParamId> (model::ParamId::ReverbSend) : std::nullopt;
    }

    void DecaTrackEditor::selectLockStep (int key, bool shift, bool add)
    {
        const int step = stepPage * ui::kNumSteps + key;
        const int track = selectedTrack;

        if (step >= trackLength())
            return;

        if (shift) // Maj + clic droit : efface les p-locks du pas
        {
            const auto ref = editRef();
            const bool cleared = processor.editProject (lockLabel ("Locks", track, step), [&] (model::Project& p)
            {
                session::clearStepLocks (p, ref, track, step);
            });
            refreshProject();
            showMessage (cleared ? "P" + juce::String (step + 1) + " LOCKS CLEARED" : "P" + juce::String (step + 1) + " HAS NO LOCK");
            return;
        }

        const auto bit = [] (int s) { return std::uint64_t { 1 } << s; };

        if (add && lockStep >= 0) // le dernier ajouté est celui dont les valeurs sont montrées
        {
            if (step == lockStep)
            {
                lockStep = -1;

                for (int other = 0; other < 64 && lockStep < 0; ++other)
                    if ((moreSteps & bit (other)) != 0)
                        lockStep = other;

                if (lockStep >= 0)
                    moreSteps &= ~bit (lockStep);
            }
            else if ((moreSteps & bit (step)) != 0)
                moreSteps &= ~bit (step);
            else
            {
                moreSteps |= bit (lockStep);
                lockStep = step;
            }
        }
        else // un seul pas ; le même, seul, le quitte
        {
            lockStep = lockStep == step && moreSteps == 0 ? -1 : step;
            moreSteps = 0;
        }

        refreshSample(); // un verrou de sample change le sample montré
    }

    void DecaTrackEditor::clearLockStep()
    {
        if (lockStep < 0)
            return;

        const int track = selectedTrack;
        const int step = lockStep;
        const auto steps = selectedSteps();
        const auto ref = editRef();
        processor.editProject (lockLabel ("Locks", track, step), [&] (model::Project& p)
        {
            forEachStep (steps, [&] (int s) { session::clearStepLocks (p, ref, track, s); });
        });
        refreshProject();
        showMessage (moreSteps != 0 ? juce::String ("LOCKS CLEARED") : "P" + juce::String (step + 1) + " LOCKS CLEARED");
    }

    void DecaTrackEditor::validateLockStep()
    {
        if (lockStep >= trackLength())
            lockStep = -1;

        if (const int length = trackLength(); length < 64) // les autres pas sortis de la piste
            moreSteps &= (std::uint64_t { 1 } << length) - 1;
    }

    // ---- Page SETUP : réglages du sample du slot (slices, BPM), sans p-lock ----------------------

    bool DecaTrackEditor::setSetupKnob (int knob, float position, std::uint64_t mergeId)
    {
        const auto which = session::pageSetupKnob (shownPage(), knob - ui::kKnobFirstParam);

        if (which == session::SetupKnob::None)
            return false;

        if (which == session::SetupKnob::Machine) // module 2.10
        {
            setMachineKnob (position, mergeId);
            return true;
        }

        const auto& s = sound (selectedTrack);
        const int slot = currentSlot();
        const bool hasSlot = (s.machine == model::MachineType::Flex && model::isPlayableFlexSlot (slot))
                             || (s.machine == model::MachineType::Static && model::isValidStaticSlot (slot));

        if (! hasSlot)
        {
            showMessage ("NO SAMPLE");
            return true;
        }

        const auto machine = s.machine;
        const auto current = project.sampleSetup (machine, slot);
        auto next = session::knobToSetup (which, position, current);

        if (which == session::SetupKnob::Transients && isRecorderSlot (slot)) // ni fichier ni analyse
        {
            showMessage ("TRES : NOT ON A RECORDER");
            return true;
        }

        if (which == session::SetupKnob::Transients && next.transientDb != current.transientDb)
        {
            const auto& file = machine == model::MachineType::Static ? project.staticSample (slot) : project.flexSample (slot);
            double rate = 0.0;
            const auto* audio = decodedSampleFile (file, rate);

            if (audio == nullptr)
            {
                showMessage ("UNREADABLE FILE");
                return true;
            }

            const int found = session::applyTransientSlices (next, *audio, rate, next.transientDb);
            showMessage (next.transientDb <= 0.0f ? juce::String ("TRES OFF : NO SLICES")
                         : found > 0 ? juce::String (found) + " SLICES"
                                     : juce::String ("NO TRANSIENT"));
        }

        if (next != current)
        {
            const char* what = which == session::SetupKnob::Slices ? "Slices" : (which == session::SetupKnob::Bpm ? "BPM" : "Transients");
            const auto label = std::string (what) + " slot " + std::to_string (slot + 1);
            processor.editProject (label, [&] (model::Project& p) { p.setSampleSetup (machine, slot, next); }, mergeId);
        }

        return true;
    }

    // ---- Encodeurs : MASTER, LEVEL (tranche de la piste), A..F (paramètres de la part) ---------

    float DecaTrackEditor::knobValue (int knob) const
    {
        if (knob == ui::kKnobMaster) return session::levelDbToKnob (project.masterLevelDb);
        if (knob == ui::kKnobLevel)  return session::levelDbToKnob (project.trackMix (selectedTrack).levelDb);
        if (sliceEditor)             return sliceKnobValue (knob - ui::kKnobFirstParam);

        if (const auto which = session::pageSetupKnob (shownPage(), knob - ui::kKnobFirstParam); which == session::SetupKnob::Machine)
            return session::machineToKnob (sound (selectedTrack).machine);
        else if (which != session::SetupKnob::None)
            return session::setupToKnob (which, project.sampleSetup (sound (selectedTrack).machine, currentSlot()));

        const auto id = knobParam (knob);

        if (! id)
            return 0.0f;

        return session::paramToKnob (*id, paramValue (*id));
    }

    void DecaTrackEditor::setKnobValue (int knob, float value, std::uint64_t mergeId)
    {
        syncHeldLock(); // Maj enfoncé après la lettre, ou contrôleur MIDI

        if (mergeId != 0 && mergeId == endedGesture) // la lettre est relâchée, pas l'encodeur : sans effet
            return;

        const int track = selectedTrack;
        value = juce::jlimit (0.0f, 1.0f, value);

        if (knob == ui::kKnobMaster)
        {
            processor.editProject ("Master", [&] (model::Project& p) { p.setMasterLevel (session::knobToLevelDb (value)); }, mergeId);
        }
        else if (knob == ui::kKnobLevel)
        {
            processor.editProject (trackLabel ("Level", track), [&] (model::Project& p)
            {
                auto mix = p.trackMix (track);
                mix.setLevelDb (session::knobToLevelDb (value));
                p.setTrackMix (track, mix);
            }, mergeId);
        }
        else if (sliceEditor)
        {
            setSliceKnob (knob - ui::kKnobFirstParam, value, mergeId);
        }
        else if (setSetupKnob (knob, value, mergeId))
        {
        }
        else if (const auto id = knobParam (knob); id && lockedStep() >= 0)
        {
            const auto ref = editRef();
            const int step = lockStep;
            const float newValue = session::knobToParam (*id, value);
            const auto steps = lockableSteps (selectedSteps());
            bool changes = false;

            if (steps == 0)
                showRecOff(); // pas vide : un verrou y créerait un trig

            if (holdingLock)
            {
                stepHolds.markLocked();
                heldGesture = mergeId;
            }

            forEachStep (steps, [&] (int s)
            {
                changes = changes || ! session::isLocked (project, ref, track, s, *id)
                          || session::stepParamValue (project, ref, track, s, *id) != newValue;
            });

            if (changes)
                processor.editProject (lockLabel (model::paramInfo (*id).name, track, step), [&] (model::Project& p)
                {
                    forEachStep (steps, [&] (int s) { session::setStepLock (p, ref, track, s, *id, newValue); });
                }, mergeId);
        }
        else if (id && sceneEdit())
        {
            setSceneKnob (*id, session::knobToParam (*id, value), mergeId);
        }
        else if (id)
        {
            if (! session::pageLockable (shownPage()) && (lockStep >= 0 || inSceneMode()))
                showMessage ("NO LOCK ON THIS PAGE");

            const auto ref = editRef();
            const float newValue = session::knobToParam (*id, value);

            if (sound (track).param (*id) != newValue)
                processor.editProject (trackLabel (model::paramInfo (*id).name, track), [&] (model::Project& p)
                {
                    auto& edited = p.editPart (ref.bank, p.pattern (ref.bank, ref.pattern).partIndex).track (track);

                    if (*id == model::ParamId::Fx1Type) // FX1 : un effet, le filtre ou l'EQ
                        session::chooseFx1 (edited, juce::roundToInt (newValue));
                    else if (model::isFxParam (*id) && model::fxKnobOf (*id) < 0) // type d'effet : réglages par défaut du type
                        session::setFxType (edited, model::fxSlotOf (*id), newValue);
                    else
                        edited.setParam (*id, newValue);
                }, mergeId);
        }

        refreshProject();
    }

    void DecaTrackEditor::resetKnob (int knob)
    {
        syncHeldLock();

        if (holdingLock)
            stepHolds.markLocked();

        if (knob == ui::kKnobMaster || knob == ui::kKnobLevel)
        {
            setKnobValue (knob, session::levelDbToKnob (0.0f), 0);
        }
        else if (sliceEditor)
        {
            // pas de valeur par défaut dans l'éditeur de slices
        }
        else if (session::pageSetupKnob (shownPage(), knob - ui::kKnobFirstParam) != session::SetupKnob::None)
        {
            // MACH : FLEX, sauf sur une piste MIDI du mode Octatrack (dernière position). Sinon slices
            // off, BPM inconnu.
            const bool midiMachine = project.octatrack && model::isOctaMidiTrack (selectedTrack)
                                     && session::pageSetupKnob (shownPage(), knob - ui::kKnobFirstParam) == session::SetupKnob::Machine;
            setKnobValue (knob, midiMachine ? 1.0f : 0.0f, 0);
        }
        else if (const auto id = knobParam (knob); id && lockedStep() >= 0) // pas sélectionné : enlève le lock
        {
            const int track = selectedTrack;
            const int step = lockStep;
            const auto steps = selectedSteps();
            const auto ref = editRef();
            processor.editProject (lockLabel ("Unlock", track, step), [&] (model::Project& p)
            {
                forEachStep (steps, [&] (int s) { session::clearStepLock (p, ref, track, s, *id); });
            });
            refreshProject();
        }
        else if (id && sceneEdit()) // mode scène : enlève le lock de la scène
        {
            resetSceneKnob (*id);
        }
        else if (id)
            setKnobValue (knob, session::paramToKnob (*id, session::fxParamDefault (sound (selectedTrack), *id)), 0);
    }
}
