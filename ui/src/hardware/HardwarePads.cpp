#include "HardwareView.h"
#include "HardwareGeometry.h"
#include "OctaStyle.h"
#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "grid/GridStyle.h"

#include <decatrack/core/session/BankEditing.h>
#include <decatrack/core/session/ControlMapping.h>
#include <decatrack/core/session/FxMapping.h>
#include <decatrack/core/session/PatternEditing.h>
#include <decatrack/core/session/SceneEditing.h>
#include <decatrack/core/session/TrigEditing.h>

// Façade matérielle : dessin de la rangée de pads (pas sous REC, sinon pistes ou touches du mode).
namespace decatrack::ui
{
    using grid::drawPadLetter;
    using grid::font;
    using grid::lcd;
    using grid::mono;
    using grid::text;

    void HardwareView::drawPads (juce::Graphics& g) const
    {
        if (sequencer())
        {
            drawSequencer (g);
            return;
        }

        drawWell (g, hw::kPadWell);
        const auto kind = pads();

        // Hors des pas : les pads ont un autre rôle, le pas joué de la piste choisie est un trait blanc sous le pad.
        const auto runner = [&]
        {
            const auto& pat = editor.pattern();
            const int played = editor.playing ? session::playingStep (pat, editor.selectedTrack, editor.trackTicks[(size_t) editor.selectedTrack]) : -1;

            if (played < 0 || session::pageOfStep (played) != editor.stepPage)
                return;

            const auto cell = hw::pad (played % kNumSteps);
            g.setColour (colours::metalMark());
            g.fillRoundedRectangle (cell.getX() + 6.0f, cell.getBottom() - 6.0f, cell.getWidth() - 12.0f, 3.5f, 1.5f);
        };

        if (kind == Pads::Tracks) // REC éteint : un pad par piste, les suivants restent éteints
        {
            for (int i = 0; i < kNumSteps; ++i)
                drawTrackPad (g, i);

            runner();
            return;
        }

        if (kind != Pads::Steps) // les touches du mode, avec leurs couleurs et leurs noms
        {
            for (int i = 0; i < kNumSteps; ++i)
            {
                KeyLook look;
                juce::String label = juce::String (i + 1);

                if (kind == Pads::Freeze)
                    editor.freezeKeyLook (i, look, label);
                else if (kind == Pads::Scene)
                    editor.sceneStepLook (i, look);
                else if (kind == Pads::Chain)
                    editor.chainKeyLook (i, look);
                else if (kind == Pads::Patterns || kind == Pads::Banks)
                    editor.pickKeyLook (i, look, label);
                else
                    editor.playKeyLook (i, look, label);

                if (label.isNotEmpty())
                {
                    key (g, { Zone::Pad, i }, label, look);
                    drawPadLetter (g, hw::pad (i), i);
                }
            }

            runner();
            return;
        }

        const auto& pattern = editor.pattern();
        const int track = editor.selectedTrack;

        for (int i = 0; i < kNumSteps; ++i)
        {
            const int index = editor.stepPage * kNumSteps + i;
            const bool inside = index < pattern.trackLength (track);
            const auto& step = pattern.step (track, index);
            const auto cell = hw::pad (i);
            const bool trig = inside && step.hasTrig();
            const bool spent = step.isOneShot() && (editor.spentOneShots >> track & 1u) != 0;
            drawPad (g, cell, grid::trigColour (step), ! trig ? 0.0f : (spent ? 0.35f : 1.0f));
            const auto face = cell.reduced (3.0f);

            text (g, juce::String (index + 1), face.withTrimmedBottom (face.getHeight() - 20.0f), font (12.0f, true),
                  ! inside ? colours::metalSilk().withAlpha (0.3f) : (trig ? colours::metalMark() : colours::metalInk()));
            drawPadLetter (g, cell, i, trig ? colours::metalMark() : colours::metalLetter());

            if (inside && trig && ! step.condition.isNone())
                text (g, juce::String (session::formatCondition (step.condition)).replace ("COND ", ""), face, font (10.0f, true),
                      colours::metalMark());

            if (inside && ! step.locks.empty())
                drawLed (g, { face.getRight() - 4.5f, face.getY() + 4.5f }, 2.4f, trig ? juce::Colours::white : colours::teal, true);

            if (trig)
                grid::drawTrigMarks (g, cell, step, spent);

            if (inside && step.record)
                grid::drawRecordDot (g, { face.getX() + 2.0f, face.getY() + 2.0f, 6.0f, 6.0f }, step,
                                     (editor.spentRecordOneShots >> track & 1u) != 0);

            if (index < 64 && (editor.selectedSteps() >> index & 1u) != 0)
            {
                g.setColour (juce::Colours::white);
                g.drawRoundedRectangle (cell.expanded (2.0f), 7.0f, 2.0f);
            }

            if (editor.playing && session::playingStep (pattern, track, editor.trackTicks[(size_t) track]) == index)
            {
                g.setColour (colours::metalMark().withAlpha (0.85f));
                g.drawRoundedRectangle (cell.reduced (0.5f), 5.0f, 2.4f);
            }
        }
    }

    // Pad d'une piste (REC éteint) : allumé tant qu'elle sonne ou que le pad est tenu.
    void HardwareView::drawTrackPad (juce::Graphics& g, int index) const
    {
        const auto cell = hw::pad (index);

        if (index >= kNumTracks)
        {
            drawPad (g, cell, colours::accent, 0.0f);
            return;
        }

        KeyLook look;
        editor.trigPadLook (index, look);
        const bool sounding = editor.trackStates[(size_t) index] != TrackState::Stopped;
        const bool chosen = index == editor.selectedTrack;
        const float glow = look.pressed ? 1.0f : (sounding && ! look.dim ? 0.8f : (chosen ? 0.4f : 0.0f));
        drawPad (g, cell, colours::accent, glow);
        drawLed (g, { cell.getCentreX(), cell.getY() - 12.0f }, 3.0f, colours::accent, chosen || glow >= 0.8f);
        const auto face = cell.reduced (3.0f);
        text (g, "T" + juce::String (index + 1), face.withTrimmedBottom (face.getHeight() - 24.0f), font (12.0f, true),
              look.dim ? colours::metalSilk().withAlpha (0.3f) : (glow > 0.0f ? colours::metalMark() : colours::metalInk()));
        drawPadLetter (g, cell, index, glow >= 0.8f ? colours::metalMark() : colours::metalLetter());

        const auto& mix = editor.project.trackMix (index);
        const bool octa = editor.project.octatrack;
        const auto machine = editor.sound (index).machine;
        const bool wrong = ! editor.project.allowsMachine (index, machine);
        const auto state = editor.project.isMaster (index) && ! octa ? "MASTER" : mix.mute ? "MUTE" : mix.solo ? "SOLO"
                           : mix.cue ? "CUE" : "";

        if (! wrong)
            text (g, state, face.withSizeKeepingCentre (face.getWidth(), 14.0f), font (10.0f, true),
                  mix.mute ? colours::red : mix.solo ? colours::metalMark() : colours::onMetal (colours::teal));

        if (! octa)
            return;

        // Mode Octatrack, sous le numéro : AUDIO, MASTER ou MIDI n ; non conforme : la machine et NOT OK.
        const juce::Rectangle<float> tag { face.getCentreX() - 36.0f, face.getY() + 24.0f, 72.0f, 16.0f };
        const auto filled = [&] (juce::Colour fill, const juce::String& label, juce::Colour ink)
        {
            g.setColour (fill);
            g.fillRoundedRectangle (tag, 3.0f);
            text (g, label, tag, font (11.0f, true), ink);
        };

        if (wrong)
        {
            filled (octa::red, session::machineName (machine), juce::Colours::white);
            text (g, "NOT OK", tag.translated (0.0f, 20.0f), font (10.5f, true), colours::onMetal (octa::red));
            g.setColour (octa::red);
            g.drawRoundedRectangle (cell.expanded (1.0f), 7.0f, 3.0f);
        }
        else if (model::isOctaMidiTrack (index))
            filled (octa::blue, "MIDI " + juce::String (index - model::kOctaAudioTracks + 1), octa::darkInk);
        else if (editor.project.isMaster (index))
            filled (colours::accent, "MASTER", octa::darkInk);
        else
            text (g, "AUDIO", tag, font (10.0f, true), colours::onMetal (colours::accent).withAlpha (0.7f));
    }

    // Piste et sample, pattern et part, puis ce que font les pads.
    juce::String HardwareView::statusInfo() const
    {
        using Mode = DecaTrackEditor::StepMode;

        const auto info = editor.makeScreenInfo();
        const auto kind = pads();
        juce::String role;

        if (kind == Pads::Steps)
        {
            const int first = editor.stepPage * kNumSteps + 1;
            role = juce::String (editor.stepMode == Mode::Record ? "REC TRIGS " : "GRID REC : STEPS ")
                   + juce::String (first) + "-" + juce::String (first + kNumSteps - 1);
        }
        else if (kind == Pads::Tracks)
            role = sequencer() ? "LETTERS : PLAY THE TRACKS" : "PADS : PLAY THE TRACKS";
        else if (editor.stepMode == Mode::Chrom)
            role = "PADS : " + (editor.trackScale() > 0 ? editor.scaleName() : juce::String ("CHROMATIC"));
        else
            role = juce::String ("PADS : ") + (editor.stepMode == Mode::Velocities ? "VELOCITIES"
                                                : editor.stepMode == Mode::Retrigs ? "RETRIGS"
                                                : editor.stepMode == Mode::Slice   ? "SLICES" : "SLOTS");

        if (kind == Pads::Play && sequencer()) // grille : la ligne de la piste choisie
            role = "ROW " + role;

        const int track = editor.selectedTrack;
        const bool midiTrack = editor.project.octatrack && model::isOctaMidiTrack (track)
                               && model::isMidiMachine (editor.sound (track).machine);
        const auto what = midiTrack ? "MIDI " + juce::String (track - model::kOctaAudioTracks + 1) : info.slotText;

        return "T" + juce::String (track + 1) + "  " + what
               + (info.fileName.isNotEmpty() && ! midiTrack ? "  " + info.fileName : juce::String())
               + "    |    " + juce::String (session::patternName (editor.shownPattern))
               + "  PART " + juce::String (editor.pattern().partIndex + 1) + "    |    " + role;
    }
}
