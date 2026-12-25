#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <decatrack/core/control/DelayControl.h>
#include <decatrack/core/control/PadModes.h>
#include <decatrack/core/session/LockEditing.h>
#include <decatrack/core/session/SceneEditing.h>

// Freeze du delay. Pas sélectionné : la touche pose un p-lock ; mode scène : un lock de scène. Sinon
// elle gèle en direct (bascule), et les pads passent en « delay control » : 16 vitesses de boucle,
// les cases de l'écran choisissent les pistes gelées.
namespace decatrack
{
    namespace
    {
        constexpr auto kFreeze = model::ParamId::Freeze;

        juce::String trackName (int track) { return "T" + juce::String (track + 1); }
    }

    bool DecaTrackEditor::hasDelay (int track) const
    {
        constexpr auto delay = static_cast<float> (static_cast<int> (fx::FxType::Delay));
        const auto& s = sound (track);
        return s.param (model::ParamId::Fx1Type) == delay || s.param (model::ParamId::Fx2Type) == delay;
    }

    void DecaTrackEditor::pressFreeze (bool shift)
    {
        if (freezeLatched) // une nouvelle pression déverrouille
        {
            freezeLatched = false;
            releaseFreeze();
            showMessage ("FREEZE OFF");
            return;
        }

        const int track = selectedTrack;
        const int step = lockStep;

        if (step >= 0 || inSceneMode())
        {
            if (! hasDelay (track))
                showMessage (trackName (track) + " : NO DELAY");
            else if (step >= 0)
            {
                const auto ref = editRef();
                const bool locked = session::isLocked (project, ref, track, step, kFreeze);

                const auto steps = locked ? selectedSteps() : lockableSteps (selectedSteps());

                if (steps == 0)
                {
                    showRecOff();
                    return;
                }

                processor.editProject ("Freeze " + std::to_string (step + 1), [&] (model::Project& p)
                {
                    forEachStep (steps, [&] (int s)
                    {
                        if (locked)
                            session::clearStepLock (p, ref, track, s, kFreeze);
                        else
                            session::setStepLock (p, ref, track, s, kFreeze, 1.0f);
                    });
                });
                refreshProject();
                showMessage ("P" + juce::String (step + 1) + (locked ? " NO FREEZE" : " FREEZE"));
            }
            else
            {
                const int bank = editRef().bank;
                const int part = pattern().partIndex;
                const int scene = editedScene();
                const bool locked = session::isSceneLocked (project, bank, part, scene, track, kFreeze);

                processor.editProject ("Freeze scene " + std::to_string (scene + 1), [&] (model::Project& p)
                {
                    if (locked)
                        session::clearSceneLock (p, bank, part, scene, track, kFreeze);
                    else
                        session::setSceneLock (p, bank, part, scene, track, kFreeze, 1.0f);
                });
                refreshProject();
                showMessage ("SCENE " + juce::String (scene + 1) + " " + trackName (track)
                             + (locked ? " NO FREEZE" : " FREEZE"));
            }

            return;
        }

        bool any = false;

        for (int t = 0; t < kNumTracks; ++t)
            any = any || hasDelay (t);

        if (! any)
        {
            showMessage ("NO DELAY");
            return;
        }

        freezeTracks = hasDelay (track) ? 1u << track : 0u; // sinon : choisir avec les touches T
        freezeTime = 0;
        freezeRate = 0;
        freezeHeld = ! shift;
        freezeLatched = shift;
        publishFreeze();
        showMessage ({});
    }

    void DecaTrackEditor::releaseFreeze()
    {
        freezeKeyDown = false;
        freezeHeld = false;
        publishFreeze();
        repaint();
    }

    void DecaTrackEditor::pressFreezeStep (int key) // 16 vitesses, la boucle du delay seule repart (aucune note)
    {
        if (key >= control::kNumPadRates)
            return;

        const int rate = control::kPadRetrigRates[(size_t) key];
        freezeRate = freezeRate == rate ? 0 : rate; // une seconde pression : retour au TIME du delay
        freezeTime = 0;
        publishFreeze();
        showMessage ({});
    }

    void DecaTrackEditor::pressFreezeTrack (int track)
    {
        if (! hasDelay (track))
        {
            showMessage (trackName (track) + " : NO DELAY");
            return;
        }

        freezeTracks ^= 1u << track;
        publishFreeze();
        showMessage ({});
    }

    void DecaTrackEditor::publishFreeze()
    {
        const bool active = delayControl();
        processor.getEngine().setFreeze (active ? freezeTracks : 0u, active ? freezeTime : 0, active ? freezeRate : 0);
    }

    void DecaTrackEditor::restoreFreeze()
    {
        freezeTracks = processor.getEngine().freezeMask();
        freezeTime = processor.getEngine().freezeTime();
        freezeRate = processor.getEngine().freezeRate();
        freezeLatched = freezeTracks != 0;
    }

    bool DecaTrackEditor::freezeShown() const
    {
        if (delayControl())
            return true;

        if (lockStep >= 0)
            return session::isLocked (project, editRef(), selectedTrack, lockStep, kFreeze);

        return inSceneMode()
               && session::isSceneLocked (project, editRef().bank, pattern().partIndex, editedScene(), selectedTrack, kFreeze);
    }

    void DecaTrackEditor::freezeKeyLook (int key, ui::KeyLook& look, juce::String& label) const
    {
        if (key >= control::kNumPadRates)
        {
            look.dim = true;
            label = {};
            return;
        }

        const int rate = control::kPadRetrigRates[(size_t) key];
        label = "1/" + juce::String (rate);
        look.light = rate == freezeRate ? ui::colours::accent : ui::colours::teal;
        look.glow = rate == freezeRate ? 1.0f : 0.35f;
    }

    juce::String DecaTrackEditor::freezePrompt() const
    {
        juce::String tracks;

        for (int t = 0; t < kNumTracks; ++t)
            if ((freezeTracks >> t & 1u) != 0)
                tracks += " " + trackName (t);

        return "FREEZE  delay retrig " + (freezeRate > 0 ? "1/" + juce::String (freezeRate) : juce::String ("TIME"))
               + (tracks.isEmpty() ? juce::String ("  CHOOSE T") : " " + tracks);
    }
}
