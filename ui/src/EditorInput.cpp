#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "hardware/HardwareView.h"

#include <decatrack/core/session/ControlMapping.h>

#include <cmath>
#include <utility>


// Clavier et piste visée ; la souris est dans les composants de ui/src/grid et ui/src/hardware.
namespace decatrack
{
    int DecaTrackEditor::trackAt (juce::Point<float> basePos) const noexcept
    {
        return hardwareView->trackAt (basePos);
    }

    // ---- Souris et clavier ------------------------------------------------------------------------

    bool DecaTrackEditor::keyPressed (const juce::KeyPress& key)
    {
        const auto mods = key.getModifiers();

        if (importOverlay != nullptr) // import en cours : rien ne doit changer
            return true;

        // Maj + X : l'autre interface (grille <-> façade), comme le menu de PROJECT.
        if (mods.isShiftDown() && ! mods.isCommandDown() && ! mods.isCtrlDown() && ! mods.isAltDown()
            && (key.getKeyCode() == 'X' || key.getKeyCode() == 'x'))
        {
            setHardwarePanel (! hardwarePanel);
            return true;
        }

        if (key.getKeyCode() == juce::KeyPress::escapeKey && cancelMidiLearn())
        {
            repaint();
            return true;
        }

        if (key.getKeyCode() == juce::KeyPress::spaceKey && ! hostTransport)
        {
            togglePlay (! processor.playRequested()); // Espace arrête aussi un pré-compte
            return true;
        }

        if (handleBrowserKey (key)) // navigateur ouvert : flèches, Entrée, Échap (EditorBrowser.cpp)
        {
            repaint();
            return true;
        }

        if (handlePresetKey (key)) // navigateur de presets et de kits (EditorPresetOps.cpp)
        {
            hardwareView->syncPresets();
            repaint();
            return true;
        }

        if (hardwareView->handleMenuKey (key)) // menus TRIG MODE, PART et PRESET / KIT
        {
            repaint();
            return true;
        }

        if (handlePartKey (key)) // façade : P + 1..4
        {
            repaint();
            return true;
        }

        if (key.getKeyCode() == juce::KeyPress::escapeKey && chaining())
        {
            cancelBankMode();
            repaint();
            return true;
        }

        if (key.getKeyCode() == juce::KeyPress::escapeKey && picking())
        {
            setStepMode (StepMode::Trig);
            repaint();
            return true;
        }

        if (key.getKeyCode() == juce::KeyPress::escapeKey && inSceneMode())
        {
            setStepMode (StepMode::Trig);
            repaint();
            return true;
        }

        if ((key.getKeyCode() == juce::KeyPress::deleteKey || key.getKeyCode() == juce::KeyPress::backspaceKey) && inSceneMode())
        {
            clearSceneTrackLocks();
            repaint();
            return true;
        }

        if (key.getKeyCode() == juce::KeyPress::escapeKey && lockStep >= 0)
        {
            lockStep = -1;
            repaint();
            return true;
        }

        if (key.getKeyCode() == juce::KeyPress::escapeKey
            && (inPlayMode() || stepMode == StepMode::Slots))
        {
            setStepMode (StepMode::Trig);
            repaint();
            return true;
        }

        if ((key.getKeyCode() == juce::KeyPress::deleteKey || key.getKeyCode() == juce::KeyPress::backspaceKey)
            && stepMode == StepMode::Slots && lockStep < 0)
        {
            clearCurrentSlot();
            repaint();
            return true;
        }

        if ((key.getKeyCode() == juce::KeyPress::deleteKey || key.getKeyCode() == juce::KeyPress::backspaceKey) && lockStep >= 0)
        {
            clearLockStep();
            repaint();
            return true;
        }

        // Pas sélectionné : Ctrl+C le copie, Ctrl+V colle.
        if (mods.isCommandDown() && lockStep >= 0 && (key.getKeyCode() == 'C' || key.getKeyCode() == 'V'))
        {
            editStepClipboard (key.getKeyCode() == 'C' ? 0 : 2);
            repaint();
            return true;
        }

        // Grille, Maj + gauche / droite : mode des pads (avant les flèches du pas sélectionné).
        if (! hardwarePanel && mods.isShiftDown() && ! mods.isCommandDown()
            && (key.getKeyCode() == juce::KeyPress::leftKey || key.getKeyCode() == juce::KeyPress::rightKey))
        {
            cycleTrigMode (key.getKeyCode() == juce::KeyPress::rightKey ? 1 : -1);
            repaint();
            return true;
        }

        if (handleRecordKey (key)) // Maj + R (EditorNoteRecord.cpp)
        {
            repaint();
            return true;
        }

        if (handleStepShortcut (key)) // A..I, Q..K : les 16 pas (EditorShortcuts.cpp)
            return true;

        if (handleTrigKey (key)) // flèches, W (EditorTrigs.cpp)
        {
            repaint();
            return true;
        }

        if (handleProjectKey (key)) // Ctrl+S, O, N (EditorProject.cpp)
            return true;

        if (mods.isCommandDown() && (key.getKeyCode() == 'Z' || key.getKeyCode() == 'Y'))
        {
            undoRedo (key.getKeyCode() == 'Y' || mods.isShiftDown());
            repaint();
            return true;
        }

        return false;
    }
}
