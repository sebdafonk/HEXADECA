#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "hardware/HardwareView.h"

#include <decatrack/core/control/PadModes.h>

// Façade : les modes des pads du menu TRIG MODE (TRACKS, VELOCITIES, RETRIGS, SLICE, SLOT) et les parts au clavier (P + 1..4). Le menu lui-même : hardware/HardwareMenu.cpp.
namespace decatrack
{
    int DecaTrackEditor::trigMode() const
    {
        if (delayControl()) // FREEZE : les pads sont les retrigs du delay
            return -1;

        switch (stepMode)
        {
            case StepMode::Trig:       return 0;
            case StepMode::Velocities: return 1;
            case StepMode::Retrigs:    return 2;
            case StepMode::Slice:      return 3;
            case StepMode::Slots:
            case StepMode::SlotPads:   return 4;
            default:                   return -1;
        }
    }

    void DecaTrackEditor::applyTrigMode (int mode)
    {
        if (mode < 0 || mode >= kNumTrigModes || mode == trigMode())
            return;

        leaveFreeze();

        constexpr StepMode kModes[kNumTrigModes] = { StepMode::Trig, StepMode::Velocities, StepMode::Retrigs,
                                                     StepMode::Slice, StepMode::SlotPads };

        if (stepMode != kModes[mode])
            setStepMode (kModes[mode]);
    }

    void DecaTrackEditor::leaveFreeze()
    {
        if (freezeLatched)
            pressFreeze (true); // relâche
        else if (freezeHeld)
            releaseFreeze();
    }

    bool DecaTrackEditor::handlePartKey (const juce::KeyPress& key)
    {
        const auto mods = key.getModifiers();

        if (mods.isCommandDown() || mods.isCtrlDown() || mods.isAltDown()
            || ! juce::KeyPress::isKeyCurrentlyDown ('P'))
            return false;

        for (int part = 0; part < model::kPartsPerBank; ++part)
        {
            // La touche du haut (quel que soit le clavier : &é"' en AZERTY) ou celle du pavé.
            if (juce::KeyPress::isKeyCurrentlyDown ('1' + part) || key.getKeyCode() == juce::KeyPress::numberPad1 + part)
            {
                choosePart (part);
                return true;
            }
        }

        return false;
    }
}
