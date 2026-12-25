#include "PanelRenderer.h"
#include "PanelAssets.h"
#include "PanelSkin.h"
#include "PanelSprites.h"

#include <decatrack/core/Constants.h>

// Habillage (pack DecaTrack_assets) : façade noire, cadres des sections,
// cuvettes, écrans, voyants, vu-mètres et crossfader. Touches et pads : PanelKeys.cpp ; encodeurs :
// PanelKnob.cpp.
namespace decatrack::ui
{
    namespace
    {
        using juce::Colour;
        using juce::ColourGradient;
        using juce::Rectangle;

        inline const Colour kPanelBase { 0xff1b1c1e };
        constexpr float kShadowMargin = 34.0f; // ombres des écrans et des cuvettes

        void tile (juce::Graphics& g, const juce::Image& image, Rectangle<float> area)
        {
            g.setFillType (juce::FillType (image, juce::AffineTransform::scale (kAssetUnit * 0.5f)));
            g.fillRect (area);
        }

        void image (juce::Graphics& g, const juce::Image& source, Rectangle<float> area)
        {
            g.setOpacity (1.0f);
            g.drawImage (source, area, juce::RectanglePlacement::stretchToFit);
        }

        // Centrée sur c, à sa taille d'origine.
        void stamp (juce::Graphics& g, const juce::Image& source, juce::Point<float> c, float angle)
        {
            const float size = (float) source.getWidth() * 0.5f * kAssetUnit;
            const juce::Graphics::ScopedSaveState state (g);
            g.addTransform (juce::AffineTransform::rotation (angle, c.x, c.y));
            image (g, source, Rectangle<float> (size, size).withCentre (c));
        }

        void drawFrame (juce::Graphics& g, const PanelAssets& assets, Rectangle<float> r, const juce::String& title)
        {
            draw9 (g, assets.frameOutline, r, kFrameSlice);

            const juce::Font font { juce::FontOptions (11.0f, juce::Font::bold) };
            const float width = juce::GlyphArrangement::getStringWidth (font, title);
            g.setFont (font);
            g.setColour (colours::silk);
            g.drawText (title, Rectangle<float> (r.getX() + 9.0f, r.getY() + 3.0f, width + 4.0f, 13.0f),
                        juce::Justification::centredLeft);

            const float x = r.getX() + 19.0f + width;
            draw9 (g, assets.frameBar, { x, r.getY() + 6.5f, r.getRight() - 9.0f - x, 6.0f }, kHeaderSlice);
        }

        void paintBody (juce::Graphics& g, Rectangle<float> body, bool frames)
        {
            const juce::SharedResourcePointer<PanelAssets> assets;
            g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);

            g.setColour (kPanelBase);
            g.fillRect (body);
            image (g, assets->lighting, body);

            tile (g, assets->grain, body);

            const float left = kContentLeft + 13.0f, right = body.getWidth() - left;
            const float bottom = body.getHeight() - 14.0f;
            stamp (g, assets->screw, { left, 14.0f }, 0.5f);
            stamp (g, assets->screw, { right, 14.0f }, -0.9f);
            stamp (g, assets->screw, { left, bottom }, 1.2f);
            stamp (g, assets->screw, { right, bottom }, -0.3f);

            if (frames)
            {
                drawFrame (g, *assets, kTransportFrame.translated (kContentLeft, 0.0f), "TRANSPORT");
                drawFrame (g, *assets, kEditorFrame.translated (kContentLeft, 0.0f), "SAMPLE EDITOR");
                drawFrame (g, *assets, kSequencerFrame.translated (kContentLeft, 0.0f), "SEQUENCER");
            }

            image (g, assets->logo, { kContentLeft + 31.0f, 14.0f, 300.0f * kAssetUnit, 90.0f * kAssetUnit });
        }
    }

    void drawBody (juce::Graphics& g, bool frames)
    {
        drawSprite (g, { 0.0f, 0.0f, kBaseWidth, kBaseHeight }, 0.0f, kBodySprite, frames ? 0 : 1,
                    [frames] (juce::Graphics& s, Rectangle<float> a)
        {
            if (frames)
                paintBody (s, a, frames);
            else
                skinBody (s, a); // façade matérielle
        });
    }

    void drawWell (juce::Graphics& g, Rectangle<float> r)
    {
        if (hardwareSkin())
            return skinWell (g, r);

        drawSprite (g, r, kShadowMargin, kWellSprite, 0, [] (juce::Graphics& s, Rectangle<float> a)
        {
            const juce::SharedResourcePointer<PanelAssets> assets;
            draw9 (s, assets->well, a, kWellSlice);
        });
    }

    void drawGlass (juce::Graphics& g, Rectangle<float> r, Colour border)
    {
        if (hardwareSkin())
            return skinGlass (g, r, border);

        drawSprite (g, r, kShadowMargin, kGlassSprite, (juce::int64) border.getARGB(), [border] (juce::Graphics& s, Rectangle<float> a)
        {
            const juce::SharedResourcePointer<PanelAssets> assets;
            draw9 (s, assets->bezel, a, kBezelSlice);

            {
                const juce::Graphics::ScopedSaveState state (s);
                tile (s, assets->scanlines, a.reduced (2.0f));
            }

            draw9 (s, assets->glass, a, kGlassSlice);

            if (border != colours::lcdBorder) // panneau actif, sélection : un liseré
            {
                s.setColour (border.withAlpha (0.85f));
                s.drawRoundedRectangle (a.reduced (0.5f), 6.0f, 1.2f);
            }
        });
    }

    void drawField (juce::Graphics& g, Rectangle<float> r, bool on)
    {
        drawSprite (g, r, 12.0f, kFieldSprite, on ? 1 : 0, [on] (juce::Graphics& s, Rectangle<float> a)
        {
            const juce::SharedResourcePointer<PanelAssets> assets;
            draw9 (s, on ? assets->fieldOn : assets->fieldOff, a, kFieldSlice);
        });
    }

    void drawFader (juce::Graphics& g, const Control& c, float value)
    {
        if (hardwareSkin())
            return skinFader (g, c.bounds, value);

        const juce::SharedResourcePointer<PanelAssets> assets;
        const juce::Graphics::ScopedSaveState state (g);
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);

        const auto r = c.bounds;
        const auto slot = Rectangle<float> (r.getX(), r.getCentreY() - 3.0f, r.getWidth(), 6.0f);

        g.setColour (colours::silk.withAlpha (0.75f));
        for (int i = 0; i <= 16; ++i)
        {
            const float x = slot.getX() + slot.getWidth() * (float) i / 16.0f;
            const float h = (i % 4 == 0) ? 10.0f : 6.0f;
            g.fillRect (x - 0.5f, slot.getY() - 4 - h, 1.0f, h);
            g.fillRect (x - 0.5f, slot.getBottom() + 4, 1.0f, h);
        }

        // La glissière : le corps de l'image (290 x 9 à partir de 8, 8) couvre la course.
        const float sx = slot.getWidth() / 290.0f;
        image (g, assets->faderTrack, { slot.getX() - 8.0f * sx, slot.getY() - 8.0f * kAssetUnit,
                                        306.0f * sx, 25.0f * kAssetUnit });

        const float x = slot.getX() + juce::jlimit (0.0f, 1.0f, value) * slot.getWidth();
        image (g, assets->faderCap, { x - 24.5f * kAssetUnit, r.getCentreY() - 33.0f * kAssetUnit,
                                      61.0f * kAssetUnit, 80.0f * kAssetUnit });
    }

    void drawLed (juce::Graphics& g, juce::Point<float> centre, float radius, juce::Colour colour, bool on)
    {
        if (hardwareSkin())
            return skinLed (g, centre, radius, colour, on);

        if (radius >= 3.0f) // voyants de page : les LED du pack
        {
            const juce::SharedResourcePointer<PanelAssets> assets;
            const juce::Graphics::ScopedSaveState state (g);
            g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
            const auto& led = ! on ? assets->ledOff : colour == colours::lock ? assets->ledTeal
                              : colour == colours::red ? assets->ledRed : assets->ledAccent;
            image (g, led, Rectangle<float> (radius * 7.0f, radius * 7.0f).withCentre (centre));
            return;
        }

        g.setColour (juce::Colours::black.withAlpha (0.8f)); // petit point : dessiné
        g.fillEllipse (Rectangle<float> (radius * 2.8f, radius * 2.8f).withCentre (centre));
        g.setColour (on ? colour : Colour (0xff2a2c30));
        g.fillEllipse (Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (centre));
    }

    void drawMeter (juce::Graphics& g, Rectangle<float> bounds, float level, bool clip)
    {
        g.setColour (juce::Colours::white.withAlpha (0.10f));
        g.fillRoundedRectangle (bounds.expanded (1.2f), 3.0f);
        g.setColour (Colour (0xff040405));
        g.fillRoundedRectangle (bounds, 2.0f);

        auto inner = bounds.reduced (1.5f);
        const auto clipLed = inner.removeFromTop (4.0f);
        inner.removeFromTop (1.5f);

        g.setColour (clip ? colours::red : Colour (0xff3a1618));
        g.fillRect (clipLed);

        const float h = inner.getHeight() * juce::jlimit (0.0f, 1.0f, level);
        if (h > 0.5f)
        {
            const auto bar = inner.withTrimmedTop (inner.getHeight() - h);

            if (hardwareSkin()) // façade : des diodes vertes
                g.setColour (Colour (0xff50eb82));
            else
                g.setGradientFill (ColourGradient (colours::accent, 0, inner.getY(), colours::teal, 0, inner.getBottom(), false));

            g.fillRect (bar);
        }
    }
}
