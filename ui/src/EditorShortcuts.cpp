#include "PluginEditor.h"
#include "hardware/HardwareView.h"

// Raccourcis clavier des 16 pads et pas (AZERTY : A..I = 1 à 8, Q..K = 9 à 16) : même effet que la
// touche dans le mode en cours. La note tient tant que la touche est enfoncée. Sous REC, lettre + Maj
// désigne le pas pour les encodeurs (EditorHold.cpp).
namespace decatrack
{
    bool DecaTrackEditor::handleStepShortcut (const juce::KeyPress& key)
    {
        const auto mods = key.getModifiers();

        if (mods.isAltDown())
            return false;

        // F1..F12 : choisir la piste T1..T12 (Maj : mute), comme un clic sur sa touche ; Ctrl : solo.
        constexpr int kTrackKeys = 12; // il n'y a que douze touches F sur un clavier
        const int functionKeys[kTrackKeys] = { juce::KeyPress::F1Key, juce::KeyPress::F2Key, juce::KeyPress::F3Key,
                                               juce::KeyPress::F4Key, juce::KeyPress::F5Key, juce::KeyPress::F6Key,
                                               juce::KeyPress::F7Key, juce::KeyPress::F8Key, juce::KeyPress::F9Key,
                                               juce::KeyPress::F10Key, juce::KeyPress::F11Key, juce::KeyPress::F12Key };

        for (int track = 0; track < juce::jmin (kNumTracks, kTrackKeys); ++track)
            if (key.getKeyCode() == functionKeys[track])
            {
                if (mods.isCommandDown() || mods.isCtrlDown())
                    toggleSolo (track);
                else
                    pressTrack (track, mods.isShiftDown());

                repaint();
                return true;
            }

        if (mods.isCommandDown() || mods.isCtrlDown()) // Ctrl+Z, Ctrl+S... restent
            return false;

        const auto step = control::stepOfKey (key.getKeyCode());

        if (! step)
            return false;

        if (! heldKeys.press (*step))
            return true; // répétition automatique

        pressLetter (*step, mods.isShiftDown());
        repaint();
        return true;
    }

    bool DecaTrackEditor::keyStateChanged (bool)
    {
        bool any = heldKeys.releaseUnless ([] (char c) { return juce::KeyPress::isKeyCurrentlyDown (c); },
                                           [this] (int step) { releaseStepKey (step); });

        if (noteRecordKeyDown && ! juce::KeyPress::isKeyCurrentlyDown ('R'))
            noteRecordKeyDown = false;

        releasePanelRecKeys (false);

        if (hardwareView->pollMenu())
            any = true;

        if (freezeKeyDown && ! juce::KeyPress::isKeyCurrentlyDown ('M'))
        {
            releaseFreeze();
            any = true;
        }

        if (any)
            repaint();

        return any;
    }

    void DecaTrackEditor::focusLost (FocusChangeType) // le relâchement ne serait plus vu
    {
        noteRecordKeyDown = false;
        releasePanelRecKeys (true);

        if (freezeKeyDown)
            releaseFreeze();

        cancelStepHolds(); // ni trig retiré ni bascule REC : la touche est peut-être encore tenue

        if (heldKeys.releaseUnless ([] (char) { return false; }, [this] (int step) { releaseStepKey (step); }))
            repaint();
    }

    void DecaTrackEditor::releaseStepKey (int step)
    {
        releaseLetter (step);

        if (playedKey == step)
            releasePlayedKey();
    }
}
