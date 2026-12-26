#pragma once

#include "PanelRenderer.h"

#include <decatrack/core/control/StepShortcuts.h>
#include <decatrack/core/model/Pattern.h>

// Polices, textes et fenêtres LCD communs aux fichiers de dessin de la vue grille.
namespace decatrack::ui::grid
{
    inline juce::Font font (float size, bool bold = false)
    {
        return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
    }

    inline juce::Font mono (float size, bool bold = false)
    {
        return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), size,
                                              bold ? juce::Font::bold : juce::Font::plain));
    }

    inline void text (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r, juce::Font f, juce::Colour c,
                      juce::Justification j = juce::Justification::centred)
    {
        g.setColour (c);
        g.setFont (f);
        g.drawText (t, r, j);
    }

    inline void lcd (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour border = colours::lcdBorder)
    {
        drawGlass (g, r, border);
    }

    // La touche AZERTY d'un pad (index 0 .. 15), en bas de la touche ; rien au-delà.
    inline void drawPadLetter (juce::Graphics& g, juce::Rectangle<float> key, int index,
                               juce::Colour colour = colours::metalLetter())
    {
        if (index < 0 || index >= control::kNumStepShortcuts)
            return;

        const auto letter = juce::String::charToString ((juce::juce_wchar) control::kStepShortcutKeys[(size_t) index]);
        const auto face = key.reduced (3.0f);
        text (g, letter, face.withTrimmedTop (face.getHeight() - 11.0f), mono (10.0f, true), colour);
    }

    inline juce::Colour lcdBack { 0xff0b2c24 }; // texte en négatif (façade : PanelSkin.h)

    // Couleur d'un trig, commune à la grille et à la façade : Sample (accent), Lock (turquoise),
    // trigless (vert), one-shot (jaune).
    inline juce::Colour trigColour (const model::Step& step)
    {
        if (step.trig == model::TrigType::Trigless)
            return colours::trigless;

        if (step.trig == model::TrigType::Lock)
            return colours::lock;

        return step.isOneShot() ? colours::oneShot : colours::accent;
    }

    // Marques qui distinguent ces trigs quelle que soit la couleur d'accent (« ~ » et « 1 »), et le
    // liseré rouge d'un one-shot désarmé.
    inline void drawTrigMarks (juce::Graphics& g, juce::Rectangle<float> cell, const model::Step& step, bool spent)
    {
        if (step.isOneShot() && spent)
        {
            g.setColour (colours::red);
            g.drawRoundedRectangle (cell.reduced (1.0f), 5.0f, 1.6f);
        }

        if (step.trig != model::TrigType::Trigless && ! step.isOneShot())
            return;

        const auto face = cell.reduced (3.0f);
        text (g, step.isOneShot() ? "1" : "~", face.withTrimmedTop (face.getHeight() - 11.0f).withWidth (9.0f), mono (11.0f, true),
              colours::metalMark());
    }

    // Point d'un trig d'enregistrement : rouge ; one-shot : jaune, en anneau une fois désarmé.
    inline void drawRecordDot (juce::Graphics& g, juce::Rectangle<float> dot, const model::Step& step, bool spent)
    {
        g.setColour (step.isRecordOneShot() ? colours::oneShot : colours::red);

        if (step.isRecordOneShot() && spent)
            g.drawEllipse (dot.reduced (0.6f), 1.2f);
        else
            g.fillEllipse (dot);
    }
}
