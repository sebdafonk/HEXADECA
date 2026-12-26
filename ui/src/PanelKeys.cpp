#include "PanelRenderer.h"
#include "PanelAssets.h"
#include "PanelSkin.h"
#include "PanelSprites.h"

// Touches et pads de pas : les capuchons et les pads du pack, leur voyant et, allumés, un halo.
namespace decatrack::ui
{
    namespace
    {
        using juce::Colour;
        using juce::Rectangle;

        constexpr float kShadowMargin = 32.0f; // ombres portées et halos des sprites

        void halo (juce::Graphics& g, Rectangle<float> r, float corner, Colour light, float amount)
        {
            for (int i = 6; i >= 1; --i)
            {
                g.setColour (light.withAlpha (0.05f * amount));
                g.fillRoundedRectangle (r.expanded ((float) i), corner + (float) i);
            }
        }

        void paintKey (juce::Graphics& g, Rectangle<float> r, Colour light, float glow, bool pressed, bool teal)
        {
            const juce::SharedResourcePointer<PanelAssets> assets;
            g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);

            if (glow >= 1.0f)
                halo (g, r, 5.0f, light, glow);

            draw9 (g, pressed ? assets->buttonDown : assets->buttonCap, r, kButtonSlice);

            const bool lit = glow > 0.0f || teal;
            const auto colour = glow > 0.0f ? light : colours::lock;
            const auto& led = ! lit ? assets->ledOff : colour == colours::lock ? assets->ledTeal
                              : colour == colours::red ? assets->ledRed : assets->ledAccent;
            const float size = 32.0f * kAssetUnit;
            g.setOpacity (glow > 0.0f ? 0.4f + 0.6f * glow : 1.0f);
            g.drawImage (led, Rectangle<float> (size, size).withCentre (r.getPosition().translated (8.0f * kAssetUnit, 8.0f * kAssetUnit)),
                         juce::RectanglePlacement::stretchToFit);
        }

        // Le corps du pad (80 x 40 à partir de 44, 44 dans l'image de 168 x 134) couvre la case.
        void paintPad (juce::Graphics& g, Rectangle<float> r, Colour light, float lit)
        {
            const juce::SharedResourcePointer<PanelAssets> assets;
            g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);

            const float sx = r.getWidth() / 80.0f, sy = r.getHeight() / 40.0f;
            const Rectangle<float> area (r.getX() - 44.0f * sx, r.getY() - 44.0f * sy, 168.0f * sx, 134.0f * sy);
            g.setOpacity (1.0f);
            g.drawImage (assets->padOff, area, juce::RectanglePlacement::stretchToFit);

            if (lit > 0.0f)
            {
                g.setOpacity (lit);
                g.drawImage (light == colours::lock ? assets->padTeal : assets->padOn, area, juce::RectanglePlacement::stretchToFit);
            }
        }

        void drawIcon (juce::Graphics& g, Icon icon, Rectangle<float> r, Colour c)
        {
            const juce::SharedResourcePointer<PanelAssets> assets;
            const auto* drawing = icon == Icon::Record ? assets->iconRecord.get()
                                  : icon == Icon::Play ? assets->iconPlay.get()
                                  : icon == Icon::Stop ? assets->iconStop.get() : nullptr;

            if (drawing != nullptr) // les trois icônes du pack, à la couleur de la touche
            {
                auto copy = drawing->createCopy();
                copy->replaceColour (Colour (0xffecebe6), c);
                const float size = 30.0f * kAssetUnit;
                copy->drawWithin (g, Rectangle<float> (size, size).withCentre (r.getCentre()), juce::RectanglePlacement::centred, 1.0f);
                return;
            }

            const auto centre = r.getCentre();
            const float s = juce::jmin (r.getWidth(), r.getHeight()) * 0.22f;
            juce::Path p;

            switch (icon)
            {
                case Icon::Up:     p.addTriangle (centre.x - s, centre.y + s * 0.5f, centre.x + s, centre.y + s * 0.5f, centre.x, centre.y - s * 0.6f); break;
                case Icon::Down:   p.addTriangle (centre.x - s, centre.y - s * 0.5f, centre.x + s, centre.y - s * 0.5f, centre.x, centre.y + s * 0.6f); break;
                case Icon::Left:   p.addTriangle (centre.x + s * 0.5f, centre.y - s, centre.x + s * 0.5f, centre.y + s, centre.x - s * 0.6f, centre.y); break;
                case Icon::Right:  p.addTriangle (centre.x - s * 0.5f, centre.y - s, centre.x - s * 0.5f, centre.y + s, centre.x + s * 0.6f, centre.y); break;
                case Icon::Record:
                case Icon::Play:
                case Icon::Stop:
                case Icon::Heart: // façade seulement (PanelSkinKeys.cpp)
                case Icon::None:   return;
            }

            g.setColour (c);
            g.strokePath (p, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved));
        }
    }

    void drawPad (juce::Graphics& g, Rectangle<float> r, Colour light, float lit)
    {
        if (hardwareSkin())
            return skinPad (g, r, light, lit);

        const int level = juce::roundToInt (juce::jlimit (0.0f, 1.0f, lit) * 10.0f);
        const auto state = level == 0 ? (juce::int64) 0 : ((juce::int64) light.getARGB() * 16 + level);
        drawSprite (g, r, kShadowMargin, kPadSprite, state, [light, level] (juce::Graphics& s, Rectangle<float> a)
        { paintPad (s, a, light, (float) level / 10.0f); });
    }

    void drawKey (juce::Graphics& g, const Control& c, const KeyLook& look)
    {
        if (hardwareSkin())
            return skinKey (g, c, look);

        const auto r = c.bounds;
        const int level = juce::roundToInt (juce::jlimit (0.0f, 1.0f, look.glow) * 10.0f);
        const auto state = ((juce::int64) look.light.getARGB() * 16 + level) * 4 + (look.pressed ? 2 : 0) + (c.added ? 1 : 0);
        drawSprite (g, r, kShadowMargin, kKeySprite, state, [&look, &c, level] (juce::Graphics& s, Rectangle<float> a)
        { paintKey (s, a, look.light, (float) level / 10.0f, look.pressed, c.added); });

        // La face du capuchon ; enfoncé, elle descend avec lui.
        const auto face = r.withTrimmedBottom (2.0f).translated (0.0f, look.pressed ? 2.0f : 0.0f).reduced (1.0f, 0.0f);

        if (look.selected)
        {
            g.setColour (colours::teal);
            g.drawRoundedRectangle (face.expanded (2.0f), 6.0f, 2.4f);
        }

        if (look.locked) // coin d'une touche de pas à p-locks
        {
            g.setColour (colours::teal);
            g.fillEllipse (face.getRight() - 9.0f, face.getY() + 4.0f, 5.0f, 5.0f);
        }

        if (look.playhead)
        {
            g.setColour (juce::Colours::white.withAlpha (0.85f));
            g.drawRoundedRectangle (face.reduced (0.5f), 4.5f, 2.2f);
        }

        const bool lit = look.glow > 0.0f;
        const auto accent = lit ? look.light : colours::teal;
        auto ink = lit ? look.light.brighter (0.45f).interpolatedWith (colours::label, 1.0f - look.glow)
                       : (c.added ? colours::teal.brighter (0.7f) : colours::label);

        if (look.dim)
            ink = ink.withAlpha (0.25f);

        if (c.icon != Icon::None)
            drawIcon (g, c.icon, face, ink);
        else if (c.label.isNotEmpty())
        {
            g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));

            if ((lit || c.added) && ! look.dim) // lettres qui rayonnent
            {
                g.setColour (accent.withAlpha (0.22f));

                for (const auto offset : { juce::Point<float> { -1.2f, 0.0f }, juce::Point<float> { 1.2f, 0.0f },
                                           juce::Point<float> { 0.0f, -1.2f }, juce::Point<float> { 0.0f, 1.2f } })
                    g.drawText (c.label, face + offset, juce::Justification::centred);
            }
            else
            {
                g.setColour (juce::Colours::black.withAlpha (0.7f));
                g.drawText (c.label, face.translated (0.0f, 1.0f), juce::Justification::centred);
            }

            g.setColour (ink);
            g.drawText (c.label, face, juce::Justification::centred);
        }

        if (c.sub.isNotEmpty())
        {
            g.setColour (colours::silk.brighter (0.25f));
            g.setFont (juce::Font (juce::FontOptions (12.0f)));
            g.drawText (c.sub, Rectangle<float> (c.bounds.getX() - 30, c.bounds.getBottom() + 4, c.bounds.getWidth() + 60, 16),
                        juce::Justification::centredTop);
        }
    }
}
