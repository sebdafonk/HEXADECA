#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <decatrack/core/session/TrigEditing.h>

namespace decatrack
{
    namespace
    {
        juce::String fromUtf8 (const std::string& text) { return juce::String::fromUTF8 (text.data(), (int) text.size()); }

        std::string stepLabel (const char* what, int track, int step)
        {
            return std::string (what) + " T" + std::to_string (track + 1) + " P" + std::to_string (step + 1);
        }

        // Clics successifs sur les flèches d'un même pas : une seule étape d'undo par réglage.
        std::uint64_t mergeIdFor (std::uint64_t kind, int pattern, int track, int step)
        {
            return (kind << 40) | (static_cast<std::uint64_t> (pattern) << 24) | (static_cast<std::uint64_t> (track) << 16)
                 | static_cast<std::uint64_t> (step);
        }

        constexpr std::uint64_t kConditionMerge = 0x21;
        constexpr std::uint64_t kMicroMerge = 0x22;
    }

    // ---- Conditions et micro-timing du pas sélectionné par clic droit (module 2.2) ----------------

    void DecaTrackEditor::toggleSlide()
    {
        if (lockStep < 0 || ! pattern().step (selectedTrack, lockStep).hasTrig())
        {
            showMessage (lockStep < 0 ? "RIGHT-CLICK A STEP" : "NO TRIG ON THIS STEP");
            return;
        }

        const int track = selectedTrack;
        const bool slide = ! pattern().step (track, lockStep).slide;
        const auto ref = editRef();
        const auto steps = selectedSteps();

        processor.editProject (stepLabel ("Slide", track, lockStep), [&] (model::Project& p)
        {
            forEachStep (steps, [&] (int step) { session::setStepSlide (p, ref, track, step, slide); });
        });
        refreshProject();
        showMessage (slide ? "SLIDE ON" : "SLIDE OFF");
    }

    void DecaTrackEditor::nudgeCondition (int delta, bool shift)
    {
        if (stepMode == StepMode::Chrom) // flèches haut / bas : octave
        {
            shiftOctave (delta);
            return;
        }

        if (lockStep < 0)
        {
            showMessage ("RIGHT-CLICK A STEP");
            return;
        }

        const int track = selectedTrack;
        const int step = lockStep;
        const auto ref = editRef();

        if (! pattern().step (track, step).hasTrig())
        {
            showMessage ("P" + juce::String (step + 1) + " HAS NO TRIG");
            return;
        }

        // Maj + flèche : plus de condition.
        const auto current = session::stepCondition (project, ref, track, step);
        const auto next = shift ? model::TrigCondition {} : session::stepConditionChoice (current, delta);

        processor.editProject (stepLabel ("Condition", track, step), [&] (model::Project& p)
        {
            session::setStepCondition (p, ref, track, step, next);
        }, mergeIdFor (kConditionMerge, shownPattern, track, step));

        refreshProject();
        showMessage ("P" + juce::String (step + 1) + " " + fromUtf8 (session::formatCondition (next)));
    }

    void DecaTrackEditor::nudgeMicroTiming (int delta, bool shift)
    {
        if (lockStep < 0)
        {
            showMessage ("RIGHT-CLICK A STEP");
            return;
        }

        const int track = selectedTrack;
        const int step = lockStep;
        const auto ref = editRef();

        if (! pattern().step (track, step).hasTrig())
        {
            showMessage ("P" + juce::String (step + 1) + " HAS NO TRIG");
            return;
        }

        // Maj + flèche : à l'heure.
        const int next = shift ? 0 : juce::jlimit (model::kMinMicroTiming, model::kMaxMicroTiming,
                                                  session::stepMicroTiming (project, ref, track, step) + delta);

        processor.editProject (stepLabel ("uTime", track, step), [&] (model::Project& p)
        {
            session::setStepMicroTiming (p, ref, track, step, next);
        }, mergeIdFor (kMicroMerge, shownPattern, track, step));

        refreshProject();
        showMessage ("P" + juce::String (step + 1) + " " + fromUtf8 (session::formatMicroTiming (next)));
    }

    // ---- Mode Fill : tenu tant que la touche est enfoncée, ou verrouillé ---------------------------

    void DecaTrackEditor::pressFill (bool shift)
    {
        auto& engine = processor.getEngine();

        if (shift) // Maj + FILL (ou touche W) : verrouille ou libère
        {
            fillLatched = ! fillLatched;
            engine.setFill (fillLatched);
            showMessage (fillLatched ? "FILL ON" : "FILL OFF");
            return;
        }

        engine.setFill (true);
    }

    void DecaTrackEditor::releaseFill()
    {
        processor.getEngine().setFill (fillLatched);
    }

    bool DecaTrackEditor::fillActive() const
    {
        return processor.getEngine().fillActive();
    }

    // ---- Clavier ------------------------------------------------------------------------------------

    bool DecaTrackEditor::handleTrigKey (const juce::KeyPress& key)
    {
        // Flèches : condition (haut / bas) et micro-timing (gauche / droite) du pas sélectionné ;
        // avec Maj : remise à zéro. W : mode Fill verrouillé ou non.
        const auto mods = key.getModifiers();
        const int code = key.getKeyCode();

        if (lockStep >= 0 && ! mods.isCommandDown()
            && (code == juce::KeyPress::upKey || code == juce::KeyPress::downKey
                || code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey))
        {
            if (code == juce::KeyPress::upKey || code == juce::KeyPress::downKey)
                nudgeCondition (code == juce::KeyPress::upKey ? 1 : -1, mods.isShiftDown());
            else
                nudgeMicroTiming (code == juce::KeyPress::rightKey ? 1 : -1, mods.isShiftDown());

            return true;
        }

        // Entrée : réarme les one-shots (Maj : désarme), comme YES / NO : la piste sous REC, sinon toutes.
        if (! mods.isCommandDown() && code == juce::KeyPress::returnKey)
        {
            armOneShots (! mods.isShiftDown(), ! recOn());
            return true;
        }

        if (! mods.isCommandDown() && (code == 'W' || code == 'w'))
        {
            pressFill (true);
            return true;
        }

        // M : comme la touche FREEZE, tant qu'elle reste enfoncée ; Maj = FUNC.
        if (! mods.isCommandDown() && ! mods.isAltDown() && (code == 'M' || code == 'm'))
        {
            if (! freezeKeyDown) // répétition automatique ignorée
            {
                const bool shift = mods.isShiftDown();
                freezeKeyDown = true;
                pressFreeze (shift);
            }

            return true;
        }

        return false;
    }
}
