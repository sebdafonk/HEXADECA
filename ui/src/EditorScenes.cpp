#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <decatrack/core/session/LockEditing.h>
#include <decatrack/core/session/SceneEditing.h>

// Scènes et crossfader (module 2.7). Mode scène (touche A, B ou SCENE) : les touches de pas posent
// une des 16 scènes sur le côté choisi, les encodeurs A..F verrouillent leurs valeurs dedans.
namespace decatrack
{
    namespace
    {
        juce::String sideName (int side) { return side == model::kSceneSideA ? "A" : "B"; }

        std::string sceneLabel (const char* what, int scene) { return std::string (what) + " scene " + std::to_string (scene + 1); }

        std::string trackSceneLabel (const char* what, int track, int scene)
        {
            return std::string (what) + " T" + std::to_string (track + 1) + " SCN" + std::to_string (scene + 1);
        }
    }

    int DecaTrackEditor::editedScene() const
    {
        return session::sideScene (project, editRef().bank, pattern().partIndex, sceneSide);
    }

    int DecaTrackEditor::lockedStep (int shown) const
    {
        return session::pageLockable (shown < 0 ? shownPage() : shown) ? lockStep : -1;
    }

    bool DecaTrackEditor::sceneEdit (int shown) const
    {
        const int target = shown < 0 ? shownPage() : shown;
        return session::pageLockable (target) && ! session::isMidiPage (target) && inSceneMode(); // pas de scène pour les réglages MIDI
    }

    float DecaTrackEditor::paramValue (model::ParamId id, int shown) const
    {
        if (const int step = lockedStep (shown); step >= 0)
            return session::stepParamValue (project, editRef(), selectedTrack, step, id);

        if (sceneEdit (shown))
            return session::sceneParamValue (project, editRef().bank, pattern().partIndex, editedScene(), selectedTrack, id);

        return sound (selectedTrack).param (id);
    }

    bool DecaTrackEditor::paramLocked (model::ParamId id, int shown) const
    {
        if (const int step = lockedStep (shown); step >= 0)
            return session::isLocked (project, editRef(), selectedTrack, step, id);

        return sceneEdit (shown)
               && session::isSceneLocked (project, editRef().bank, pattern().partIndex, editedScene(), selectedTrack, id);
    }

    // ---- Touches A, B, SCENE et touches de pas ------------------------------------------------------

    void DecaTrackEditor::pressSideKey (int side, bool shift)
    {
        if (shift) // Maj + A / B : coupe ou remet ce côté du crossfader
        {
            const bool muted = ! project.sceneMute[(size_t) side];
            processor.setSceneMute (side, muted);
            refreshProject();
            showMessage ("SCENE " + sideName (side) + (muted ? " MUTE" : " ON"));
            return;
        }

        if (inSceneMode() && sceneSide == side) // la même touche revient aux trigs
        {
            setStepMode (StepMode::Trig);
            return;
        }

        sceneSide = side;

        if (! inSceneMode())
            setStepMode (StepMode::Scene);
        else
            showMessage ({});
    }

    void DecaTrackEditor::pressSceneStep (int key)
    {
        const int bank = editRef().bank;
        const int part = pattern().partIndex;
        const int side = sceneSide;

        processor.editProject ("Scene " + sideName (side).toStdString(), [&] (model::Project& p)
        {
            session::assignScene (p, bank, part, side, key);
        });
        refreshProject();
        showMessage ("SCENE " + sideName (side) + " = " + juce::String (key + 1));
    }

    // ---- Encodeurs : locks de la scène éditée ---------------------------------------------------

    void DecaTrackEditor::setSceneKnob (model::ParamId id, float value, std::uint64_t mergeId)
    {
        const int bank = editRef().bank;
        const int part = pattern().partIndex;
        const int scene = editedScene();
        const int track = selectedTrack;

        if (session::isSceneLocked (project, bank, part, scene, track, id)
            && session::sceneParamValue (project, bank, part, scene, track, id) == value)
            return;

        processor.editProject (trackSceneLabel (model::paramInfo (id).name, track, scene), [&] (model::Project& p)
        {
            session::setSceneLock (p, bank, part, scene, track, id, value);
        }, mergeId);
        refreshProject();
    }

    void DecaTrackEditor::resetSceneKnob (model::ParamId id)
    {
        const int bank = editRef().bank;
        const int part = pattern().partIndex;
        const int scene = editedScene();
        const int track = selectedTrack;

        processor.editProject (trackSceneLabel ("Unlock", track, scene), [&] (model::Project& p)
        {
            session::clearSceneLock (p, bank, part, scene, track, id);
        });
        refreshProject();
    }

    void DecaTrackEditor::clearSceneTrackLocks()
    {
        const int bank = editRef().bank;
        const int part = pattern().partIndex;
        const int scene = editedScene();
        const int track = selectedTrack;

        processor.editProject (trackSceneLabel ("Locks", track, scene), [&] (model::Project& p)
        {
            session::clearSceneTrack (p, bank, part, scene, track);
        });
        refreshProject();
        showMessage ("SCENE " + juce::String (scene + 1) + " T" + juce::String (track + 1) + " CLEARED");
    }

    void DecaTrackEditor::editSceneClipboard (int action)
    {
        const int bank = editRef().bank;
        const int part = pattern().partIndex;
        const int scene = editedScene();
        const auto name = "SCENE " + juce::String (scene + 1);

        if (action == 0)
        {
            session::copyScene (project, bank, part, scene, clipboard);
            showMessage ("COPIED " + name);
            return;
        }

        const bool paste = action == 2;

        if (paste && ! clipboard.scene)
        {
            showMessage (juce::String (juce::CharPointer_UTF8 ("Nothing to paste")));
            return;
        }

        processor.editProject (sceneLabel (paste ? "Paste" : "Clear", scene), [&] (model::Project& p)
        {
            if (paste)
                session::pasteScene (p, bank, part, scene, clipboard);
            else
                session::clearScene (p, bank, part, scene);
        });
        refreshProject();
        showMessage ((paste ? "PASTED " : "CLEARED ") + name);
    }

    // ---- Apparence et textes --------------------------------------------------------------------

    // Scène du côté édité en violet, scène de l'autre côté entourée, scènes avec des locks allumées.
    void DecaTrackEditor::sceneStepLook (int key, ui::KeyLook& look) const
    {
        const int bank = editRef().bank;
        const int part = pattern().partIndex;
        const bool used = session::sceneUsed (project, bank, part, key);

        if (key == editedScene())
        {
            look.light = ui::colours::accent;
            look.glow = 1.0f;
        }
        else if (used)
        {
            look.light = ui::colours::teal;
            look.glow = 0.45f;
        }

        look.locked = used;
        look.selected = key == session::sideScene (project, bank, part, 1 - sceneSide);
    }

    void DecaTrackEditor::sideKeyLook (int side, ui::KeyLook& look) const
    {
        const bool muted = project.sceneMute[(size_t) side];
        look.light = muted ? ui::colours::red : ui::colours::accent;
        look.glow = muted ? 0.7f : (side == model::kSceneSideA ? 1.0f - shownCrossfader : shownCrossfader);
        look.selected = inSceneMode() && sceneSide == side;
    }

    juce::String DecaTrackEditor::scenePrompt() const
    {
        const auto& part = project.part (editRef().bank, pattern().partIndex);
        int count = 0;

        for (const auto& lock : part.scene (editedScene()).locks)
            count += lock.track == selectedTrack ? 1 : 0;

        return "T" + juce::String (selectedTrack + 1) + " " + juce::String (count) + " LOCK  XFADE "
               + juce::String (juce::roundToInt (shownCrossfader * 100.0f)) + "%"
               + (project.sceneMute[(size_t) sceneSide] ? " MUTE" : "");
    }

    // ---- Crossfader -------------------------------------------------------------------------------

    void DecaTrackEditor::dragCrossfader (const ui::Control& fader, float baseX)
    {
        processor.moveCrossfader (juce::jlimit (0.0f, 1.0f, (baseX - fader.bounds.getX()) / fader.bounds.getWidth()));
        refreshCrossfader();
    }

    void DecaTrackEditor::refreshCrossfader()
    {
        const float position = processor.getCrossfader();

        if (position != shownCrossfader)
        {
            shownCrossfader = position;
            repaint();
        }
    }
}
