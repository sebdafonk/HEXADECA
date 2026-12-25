#include "PanelRenderer.h"
#include "PanelAssets.h"
#include "PanelSkin.h"
#include "PanelSprites.h"

// Encodeurs : les deux filmstrips du pack (graduations, puis corps avec son ombre), 61 positions.
namespace decatrack::ui
{
    namespace
    {
        using juce::Colour;
        using juce::Rectangle;

        constexpr int kFrames = 61, kFrameSize = 128;

        // Une image d'un filmstrip autour de l'encodeur r. Le corps fait 60 px dans une image de 128, et
        // il est dessiné 3 px plus haut que son centre.
        void drawFrame (juce::Graphics& g, Rectangle<float> r, float value, int kind)
        {
            const float diameter = r.getWidth() < 30.0f ? r.getWidth() : r.getWidth() * 0.9f;
            const float size = diameter * (float) kFrameSize / 60.0f;
            const auto area = Rectangle<float> (size, size).withCentre (r.getCentre().translated (0.0f, size * 3.0f / 128.0f));
            const int frame = juce::roundToInt (juce::jlimit (0.0f, 1.0f, value) * (float) (kFrames - 1));

            drawSprite (g, area, 0.0f, kind, frame, [frame, kind] (juce::Graphics& s, Rectangle<float> a)
            {
                const juce::SharedResourcePointer<PanelAssets> assets;
                const auto& strip = kind == kKnobSprite ? assets->knobBody : assets->knobTicks;
                s.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
                s.setOpacity (1.0f);
                s.drawImage (strip.getClippedImage ({ 0, frame * kFrameSize, kFrameSize, kFrameSize }), a,
                             juce::RectanglePlacement::stretchToFit);
            });
        }
    }

    void drawKnobCap (juce::Graphics& g, Rectangle<float> r, float value)
    {
        if (hardwareSkin())
            skinKnobCap (g, r, value);
        else
            drawFrame (g, r, value, kKnobSprite);
    }

    void drawKnobArc (juce::Graphics& g, Rectangle<float> r, float value)
    {
        if (hardwareSkin())
            skinKnobTicks (g, r, value);
        else
            drawFrame (g, r, value, kTicksSprite);
    }

    void drawDial (juce::Graphics& g, Rectangle<float> bounds, float position, bool signedValue, Colour colour, Colour ink)
    {
        constexpr float kSweep = juce::MathConstants<float>::pi * 0.75f; // de -135 à +135 degrés autour de midi
        const float size = juce::jmin (bounds.getWidth(), bounds.getHeight());
        const auto c = bounds.getCentre();
        const float radius = size * 0.5f - 2.5f;
        const float p = juce::jlimit (0.0f, 1.0f, position);
        const float angle = -kSweep + 2.0f * kSweep * p;
        const juce::PathStrokeType stroke (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

        juce::Path track;
        track.addCentredArc (c.x, c.y, radius, radius, 0.0f, -kSweep, kSweep, true);
        g.setColour (colour.withAlpha (0.22f));
        g.strokePath (track, stroke);

        const float from = signedValue ? 0.0f : -kSweep;

        if (std::abs (angle - from) > 0.02f)
        {
            juce::Path value;
            value.addCentredArc (c.x, c.y, radius, radius, 0.0f, juce::jmin (from, angle), juce::jmax (from, angle), true);
            g.setColour (colour);
            g.strokePath (value, stroke);
        }

        const float inner = radius - 5.0f;
        g.setColour (ink.withAlpha (0.12f));
        g.fillEllipse (c.x - inner, c.y - inner, inner * 2.0f, inner * 2.0f);
        g.setColour (ink);
        g.drawLine (c.x + std::sin (angle) * inner * 0.3f, c.y - std::cos (angle) * inner * 0.3f,
                    c.x + std::sin (angle) * inner, c.y - std::cos (angle) * inner, 2.0f);
    }

    void drawKnob (juce::Graphics& g, const Control& c, float value)
    {
        const auto r = c.bounds;
        const bool compact = r.getWidth() < 40.0f; // encodeurs sous les fenêtres

        drawKnobArc (g, r, value);
        drawKnobCap (g, r, value);

        g.setColour (colours::label);
        g.setFont (juce::Font (juce::FontOptions (compact ? 11.0f : 13.0f, juce::Font::bold)));
        const auto labelY = r.getBottom() + (compact ? 5.0f : 10.0f);
        g.drawText (c.label, Rectangle<float> (r.getX() - 30, labelY, r.getWidth() + 60, 16), juce::Justification::centredTop);

        if (c.sub.isNotEmpty())
        {
            g.setColour (colours::silk);
            g.setFont (juce::Font (juce::FontOptions (11.0f)));
            g.drawText (c.sub, Rectangle<float> (r.getX() - 30, r.getBottom() + 25, r.getWidth() + 60, 14), juce::Justification::centredTop);
        }
    }
}
