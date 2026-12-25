#include "HardwareView.h"
#include "HardwareGeometry.h"
#include "PanelSkin.h"
#include "PluginEditor.h"
#include "grid/GridStyle.h"

#include <decatrack/core/session/KnobText.h>

// Façade matérielle : valeur tapée au clavier (double-clic sur un réglage de l'écran), comme dans la grille.
// Entrée valide, Échap ou un clic ailleurs annule.
namespace decatrack::ui
{
    // Couleurs de l'habillage, à chaque ouverture : le menu SKIN a pu changer.
    void HardwareView::styleEntry (juce::TextEditor& field)
    {
        const ScopedHardwareSkin skin;
        field.setColour (juce::TextEditor::backgroundColourId, grid::lcdBack);
        field.setColour (juce::TextEditor::textColourId, colours::lcdInk);
        field.setColour (juce::TextEditor::outlineColourId, colours::teal);
        field.setColour (juce::TextEditor::focusedOutlineColourId, colours::teal);
        field.setColour (juce::CaretComponent::caretColourId, colours::teal);
    }

    void HardwareView::setUpEntry()
    {
        addChildComponent (entry);
        entry.setJustification (juce::Justification::centred);
        entry.setSelectAllWhenFocused (true);
        entry.onReturnKey = [this] { closeEntry (true); };
        entry.onEscapeKey = [this] { closeEntry (false); };
        entry.onFocusLost = [this] { closeEntry (false); };
    }

    void HardwareView::openEntry (int cellIndex)
    {
        const int knob = kKnobFirstParam + cellIndex; // la septième case : SEND ou HCUT
        const bool machine = cellIndex < kNumParams
                             && session::pageSetupKnob (editor.shownPage(), cellIndex) == session::SetupKnob::Machine;

        if (machine || editor.knobText (knob, 0.0f).isEmpty())
            return;

        entryKnob = knob;
        entryTarget = { editor.selectedTrack, editor.shownPage(), editor.lockedStep() };
        const auto box = hw::cell (cellIndex).withHeight (24.0f);
        entry.setBounds (toWindow (box, scale()).toNearestInt());
        styleEntry (entry);
        entry.setFont (grid::mono (14.0f * scale(), true));
        entry.setText (editor.knobText (knob, editor.knobValue (knob)), false);
        entry.setVisible (true);
        entry.grabKeyboardFocus();
        entry.selectAll();
    }

    void HardwareView::closeEntry (bool apply)
    {
        if (! entry.isVisible())
            return;

        const auto typed = entry.getText().toStdString();
        entry.setVisible (false); // avant tout : la perte du focus qui suit ne fait rien
        editor.grabKeyboardFocus();

        // La piste, la page ou le pas ont pu changer (contrôleur MIDI) : la saisie ne vaut plus.
        if (! apply || deckOpen()
            || entryTarget != EntryTarget { editor.selectedTrack, editor.shownPage(), editor.lockedStep() })
            return;

        const int knob = entryKnob;
        const auto position = session::knobFromText (
            [this, knob] (float p) { return editor.knobText (knob, p).toStdString(); }, typed);

        if (position)
            editor.setKnobValue (knob, *position, ++mergeId);
        else if (! typed.empty())
            editor.showMessage ("UNKNOWN VALUE: " + juce::String (typed));

        editor.repaint();
    }

    // Tempo tapé au clavier : double-clic sur la ligne du tempo de l'écran PROJECT. Entrée valide, Échap ou un
    // clic ailleurs annule. Dans un DAW avec Sync, le tempo est celui de l'hôte.
    void HardwareView::setUpTempoEntry()
    {
        addChildComponent (tempoEntry);
        tempoEntry.setJustification (juce::Justification::centred);
        tempoEntry.setInputRestrictions (6, "0123456789.,");
        tempoEntry.onReturnKey = [this] { closeTempoEntry (true); };
        tempoEntry.onEscapeKey = [this] { closeTempoEntry (false); };
        tempoEntry.onFocusLost = [this] { closeTempoEntry (false); };
    }

    void HardwareView::openTempoEntry()
    {
        if (editor.hostTempo)
        {
            editor.showMessage ("Tempo: set by the DAW");
            return;
        }

        const auto box = hw::kTempo.withSizeKeepingCentre (120.0f, 22.0f);
        tempoEntry.setBounds (toWindow (box, scale()).toNearestInt());
        styleEntry (tempoEntry);
        tempoEntry.setFont (grid::mono (15.0f * scale(), true));
        tempoEntry.setText (juce::String (editor.shownTempo(), 1), false);
        tempoEntry.setVisible (true);
        tempoEntry.grabKeyboardFocus();
        tempoEntry.selectAll();
    }

    void HardwareView::closeTempoEntry (bool apply)
    {
        if (! tempoEntry.isVisible())
            return;

        const auto typed = tempoEntry.getText().replaceCharacter (',', '.');
        tempoEntry.setVisible (false); // avant tout : la perte du focus qui suit ne fait rien
        editor.grabKeyboardFocus();

        if (apply && ! editor.hostTempo && typed.getDoubleValue() > 0.0) // hors limites : bornée
            editor.changeTempo (typed.getDoubleValue(), ++mergeId);

        editor.repaint();
    }
}
