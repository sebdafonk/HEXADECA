#include "PanelSkin.h"
#include "PanelAssets.h"
#include "PanelSprites.h"

// Façade matérielle : touches et pads en relief. Allumés : un halo et un liseré à leur couleur.
namespace decatrack::ui
{
    namespace
    {
        using juce::Colour;
        using juce::Rectangle;

        constexpr float kMargin = 32.0f; // ombres et halos des images
        const Colour kPlayGreen { 0xff50eb82 }, kPlayGreenLight { 0xff0c8a3c }; // sur l'aluminium clair

        void paintCap (juce::Graphics& g, const juce::Image& image, Rectangle<float> r, Colour light, float glow, float depth)
        {
            g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);

            if (glow > 0.0f)
            {
                juce::Path rim;
                rim.addRoundedRectangle (r.expanded (3.0f), 10.0f);
                juce::DropShadow (light.withAlpha (0.7f * glow), 14, {}).drawForPath (g, rim);
                g.setColour (light.withAlpha (glow));
                g.fillPath (rim);
            }

            draw9 (g, image, r, kSkinKeySlice);

            if (glow > 0.0f) // la face prend un peu de la couleur
            {
                g.setColour (light.withAlpha ((colours::lightMetal ? 0.5f : 0.14f) * glow));
                g.fillRoundedRectangle (r.reduced (2.0f, 1.0f).withTrimmedBottom (depth - 1.0f), 6.0f);
            }
        }

        // La touche ○ allumée : toute la face en rouge vif, avec un large halo (dessiné avant la touche).
        void drawRecordHalo (juce::Graphics& g, Rectangle<float> r, float glow)
        {
            juce::Path rim;
            rim.addRoundedRectangle (r.expanded (2.0f), 11.0f);
            juce::DropShadow (colours::red.withAlpha (glow), 26, {}).drawForPath (g, rim);
        }

        void drawRecordFace (juce::Graphics& g, Rectangle<float> face, float glow)
        {
            const auto lamp = face.reduced (4.0f, 3.0f);
            g.setGradientFill (juce::ColourGradient (Colour (0xffff6b5c).withAlpha (glow), 0.0f, lamp.getY(),
                                                     Colour (0xffe01b1b).withAlpha (glow), 0.0f, lamp.getBottom(), false));
            g.fillRoundedRectangle (lamp, 7.0f);
            g.setColour (juce::Colours::white.withAlpha (0.35f * glow));
            g.drawRoundedRectangle (lamp.reduced (0.6f), 6.5f, 1.2f);
        }

        void drawSymbol (juce::Graphics& g, Icon icon, Rectangle<float> face, Colour ink)
        {
            const auto c = face.getCentre();
            juce::Path p;

            switch (icon)
            {
                case Icon::Record:
                    g.setColour (ink);
                    g.drawEllipse (Rectangle<float> (13.0f, 13.0f).withCentre (c), 2.4f);
                    return;
                case Icon::Play:
                    g.setColour (colours::lightMetal ? kPlayGreenLight : kPlayGreen);
                    p.addTriangle (c.x - 6.0f, c.y - 8.0f, c.x - 6.0f, c.y + 8.0f, c.x + 8.0f, c.y);
                    g.fillPath (p);
                    return;
                case Icon::Stop:
                    g.setColour (ink);
                    g.drawRect (Rectangle<float> (13.0f, 13.0f).withCentre (c), 2.2f);
                    return;
                case Icon::Up:    p.addTriangle (c.x - 6.0f, c.y + 3.0f, c.x + 6.0f, c.y + 3.0f, c.x, c.y - 4.0f); break;
                case Icon::Down:  p.addTriangle (c.x - 6.0f, c.y - 3.0f, c.x + 6.0f, c.y - 3.0f, c.x, c.y + 4.0f); break;
                case Icon::Left:  p.addTriangle (c.x + 3.0f, c.y - 6.0f, c.x + 3.0f, c.y + 6.0f, c.x - 4.0f, c.y); break;
                case Icon::Right: p.addTriangle (c.x - 3.0f, c.y - 6.0f, c.x - 3.0f, c.y + 6.0f, c.x + 4.0f, c.y); break;
                case Icon::Heart: // touche Donate, toujours rouge
                    p.startNewSubPath (c.x, c.y + 8.0f);
                    p.cubicTo (c.x - 14.0f, c.y - 1.5f, c.x - 7.5f, c.y - 12.0f, c.x, c.y - 4.0f);
                    p.cubicTo (c.x + 7.5f, c.y - 12.0f, c.x + 14.0f, c.y - 1.5f, c.x, c.y + 8.0f);
                    p.closeSubPath();
                    g.setColour (colours::red);
                    g.fillPath (p);
                    return;
                case Icon::None:  return;
            }

            g.setColour (ink);
            g.fillPath (p);
        }
    }

    void skinPad (juce::Graphics& g, Rectangle<float> r, Colour light, float lit)
    {
        const int level = juce::roundToInt (juce::jlimit (0.0f, 1.0f, lit) * 10.0f);
        const auto state = level == 0 ? (juce::int64) 0 : ((juce::int64) light.getARGB() * 16 + level);

        drawSprite (g, r, kMargin, kSkinPadSprite, state, [light, level] (juce::Graphics& s, Rectangle<float> a)
        {
            const juce::SharedResourcePointer<PanelAssets> assets;
            paintCap (s, colours::lightMetal ? assets->hwPadLight : assets->hwPad, a, light, (float) level / 10.0f, 6.0f);
        });
    }

    void skinKey (juce::Graphics& g, const Control& c, const KeyLook& look)
    {
        const auto r = c.bounds;
        const int level = juce::roundToInt (juce::jlimit (0.0f, 1.0f, look.glow) * 10.0f);
        const auto state = ((juce::int64) look.light.getARGB() * 16 + level) * 2 + (look.pressed ? 1 : 0);
        const float depth = look.pressed ? 2.0f : 5.0f;
        const bool recording = c.icon == Icon::Record && look.glow > 0.0f;

        if (recording)
            drawRecordHalo (g, r, look.glow);

        drawSprite (g, r, kMargin, kSkinKeySprite, state, [&look, level, depth] (juce::Graphics& s, Rectangle<float> a)
        {
            const juce::SharedResourcePointer<PanelAssets> assets;
            const auto& up = colours::lightMetal ? assets->hwKeyLight : assets->hwKey;
            const auto& down = colours::lightMetal ? assets->hwKeyDownLight : assets->hwKeyDown;
            paintCap (s, look.pressed ? down : up, a, look.light, (float) level / 10.0f, depth);
        });

        const auto face = r.withTrimmedBottom (depth).translated (0.0f, look.pressed ? 2.0f : 0.0f);

        if (recording)
            drawRecordFace (g, face, look.glow);

        if (look.selected)
        {
            g.setColour (juce::Colours::white);
            g.drawRoundedRectangle (r.expanded (3.0f), 9.0f, 2.0f);

            if (colours::lightMetal) // le blanc seul se perdrait sur le gris clair
            {
                g.setColour (colours::metalInk());
                g.drawRoundedRectangle (r.expanded (1.2f), 8.0f, 1.4f);
            }
        }

        if (look.locked) // coin d'une touche de pas à p-locks
        {
            g.setColour (colours::lock);
            g.fillEllipse (face.getRight() - 9.0f, face.getY() + 4.0f, 5.0f, 5.0f);
        }

        if (look.playhead)
        {
            g.setColour (colours::metalMark().withAlpha (0.85f));
            g.drawRoundedRectangle (face.reduced (0.5f), 6.0f, 2.2f);
        }

        auto ink = colours::lightMetal ? colours::metalInk() // noir, allumée ou non : la face porte la couleur
                   : look.glow > 0.0f ? look.light.brighter (0.3f).interpolatedWith (colours::label, 1.0f - look.glow)
                                    : colours::label;

        if (look.dim)
            ink = ink.withAlpha (0.25f);

        if (c.icon == Icon::Record) // rouge au repos, blanc sur la face allumée
            drawSymbol (g, c.icon, face, colours::red.interpolatedWith (juce::Colours::white, juce::jlimit (0.0f, 1.0f, look.glow)));
        else if (c.icon != Icon::None)
            drawSymbol (g, c.icon, face, ink);
        else if (c.label.isNotEmpty())
        {
            g.setFont (juce::Font (juce::FontOptions (12.5f, juce::Font::bold)));
            g.setColour (colours::lightMetal ? juce::Colours::white.withAlpha (0.5f) : juce::Colours::black.withAlpha (0.6f));
            g.drawText (c.label, face.translated (0.0f, 1.0f), juce::Justification::centred);
            g.setColour (ink);
            g.drawText (c.label, face, juce::Justification::centred);
        }

        if (c.sub.isNotEmpty())
        {
            g.setColour (colours::metalSilk());
            g.setFont (juce::Font (juce::FontOptions (11.0f)));
            g.drawText (c.sub, Rectangle<float> (r.getX() - 30.0f, r.getBottom() + 4.0f, r.getWidth() + 60.0f, 15.0f),
                        juce::Justification::centredTop);
        }
    }
}
