#include "HardwareView.h"
#include "HardwareGeometry.h"
#include "PluginEditor.h"
#include "grid/GridStyle.h"

#include <decatrack/core/session/PatternEditing.h>
#include <decatrack/core/session/TrigEditing.h>

// Vue grille : une case du séquenceur ; sur la piste choisie, en CHROM, SLICE ou SLOT, c'est aussi un pad.
namespace decatrack::ui
{
    using grid::font;
    using grid::mono;
    using grid::text;

    void HardwareView::drawSequencerCell (juce::Graphics& g, int track, int column) const
    {
        const auto& pattern = editor.pattern();
        const int index = editor.stepPage * kNumSteps + column;
        const bool inside = index < pattern.trackLength (track);
        const bool padKey = track == editor.selectedTrack && pads() == Pads::Play;
        const auto& step = pattern.step (track, index);
        auto cell = hw::seqCell (track % kTracksPerGroup, column);
        const bool trig = inside && step.hasTrig();

        if (trig)
            cell = cell.translated ((float) step.microTiming * 0.15f, 0.0f); // le micro-timing se voit

        const bool ignored = trig && step.trig == model::TrigType::Sample && editor.project.trackMidiInput (track)
                             && ! model::isLiveMachine (editor.sound (track).machine);
        const auto light = grid::trigColour (step);
        const bool spent = step.isOneShot() && (editor.spentOneShots >> track & 1u) != 0;
        drawPad (g, cell, light, ! trig ? 0.0f : (ignored ? 0.3f : (spent ? 0.35f : 1.0f)));

        if (! inside && ! padKey) // au-delà de la longueur ; un pad, lui, joue toujours
        {
            g.setColour (juce::Colour (0xff101114).withAlpha (0.72f));
            g.fillRoundedRectangle (cell.expanded (1.0f), 6.0f);
            return;
        }

        const auto face = cell.reduced (2.0f);

        if (padKey)
            drawCellPad (g, cell, column, trig);
        else if (trig && ! step.condition.isNone())
            text (g, juce::String (session::formatCondition (step.condition)).replace ("COND ", ""), face, font (9.0f, true),
                  ignored ? colours::onMetal (light) : colours::metalMark());

        if (inside && ! step.locks.empty())
            drawLed (g, { face.getRight() - 4.0f, face.getY() + 4.0f }, 2.0f, trig ? juce::Colours::white : colours::accent, true);

        if (trig && step.slide) // trait oblique : les valeurs glissent vers le trig suivant
        {
            g.setColour (colours::metalMark().withAlpha (0.85f));
            g.drawLine (face.getRight() - 13.0f, face.getBottom() - 2.0f, face.getRight() - 3.0f, face.getBottom() - 8.0f, 1.5f);
        }

        if (trig)
            grid::drawTrigMarks (g, cell, step, spent);

        if (inside && step.record)
            grid::drawRecordDot (g, { face.getX() + 2.0f, face.getY() + 2.0f, 5.0f, 5.0f }, step,
                                 (editor.spentRecordOneShots >> track & 1u) != 0);

        if (track == editor.selectedTrack && index < 64 && (editor.selectedSteps() >> index & 1u) != 0)
        {
            g.setColour (juce::Colours::white);
            g.drawRoundedRectangle (cell.expanded (1.5f), 6.0f, 1.8f);
        }

        if (inside && editor.playing && session::playingStep (pattern, track, editor.trackTicks[(size_t) track]) == index)
        {
            g.setColour (colours::metalMark().withAlpha (0.85f));
            g.drawRoundedRectangle (cell.reduced (0.5f), 4.5f, 1.8f);
        }
    }

    // Le pad d'une case : ce que joue la touche (demi-tons, slice, slot...), par-dessus le trig qu'on voit dessous.
    void HardwareView::drawCellPad (juce::Graphics& g, juce::Rectangle<float> cell, int column, bool trig) const
    {
        KeyLook look;
        juce::String label = juce::String (column + 1);
        editor.playKeyLook (column, look, label);
        const bool held = look.pressed || (pressed.zone == Zone::Pad && pressed.index == column);

        if (held)
        {
            g.setColour (juce::Colours::white.withAlpha (0.9f));
            g.fillRoundedRectangle (cell.reduced (1.5f), 4.0f);
        }
        else if (look.selected) // valeur verrouillée sur le pas sélectionné, ou slot de la piste
        {
            g.setColour (colours::metalMark());
            g.drawRoundedRectangle (cell.reduced (2.0f), 4.0f, 1.2f);
        }

        const auto ink = held ? grid::lcdBack
                              : (trig ? colours::metalMark()
                                      : colours::onMetal (look.light).withAlpha (look.dim ? 0.3f : (look.glow >= 0.7f ? 1.0f : 0.7f)));
        text (g, label, cell, mono (11.0f, true), ink);
    }
}
