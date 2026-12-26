#include "PanelSkin.h"
#include "PanelAssets.h"
#include "PanelSprites.h"
#include "grid/GridStyle.h"
#include "hardware/HardwareGeometry.h"

// Façade matérielle : fond, écrans, encodeurs et crossfader. Touches et pads : PanelSkinKeys.cpp.
namespace decatrack::ui
{
    namespace
    {
        using juce::Colour;
        using juce::Rectangle;

        bool active = false;

        const Colour kPanelBase { 0xff1c1c1e }, kPanelLight { 0xffb6b8bb };
        const Colour kEdge { 0xff3e4046 };

        // Vis, en coordonnées du contenu : les coins et le milieu des côtés.
        constexpr float kScrews[][2] = { { 3, 14 }, { 1297, 14 }, { 3, 876 }, { 1297, 876 }, { 3, 445 }, { 1297, 445 } };

        // Le logo du pack : son violet prend la couleur d'accent ; sur l'aluminium clair, son blanc passe en noir.
        juce::Image tintedLogo (const juce::Image& source)
        {
            auto image = source.createCopy();
            const juce::Image::BitmapData pixels (image, juce::Image::BitmapData::readWrite);

            for (int y = 0; y < image.getHeight(); ++y)
                for (int x = 0; x < image.getWidth(); ++x)
                {
                    const auto c = pixels.getPixelColour (x, y);

                    if (c.getSaturation() > 0.15f && c.getHue() > 0.64f && c.getHue() < 0.85f)
                        pixels.setPixelColour (x, y, colours::accent.withMultipliedBrightness (c.getBrightness())
                                                         .withAlpha (c.getFloatAlpha()));
                    else if (colours::lightMetal)
                        pixels.setPixelColour (x, y, colours::metalInk().withAlpha (c.getFloatAlpha()));
                }

            return image;
        }

        // Aluminium brossé : des rangées fines de teintes voisines, des traits courts, puis un reflet en haut.
        // Tirage à graine fixe, dessiné une fois dans l'image du fond.
        void brush (juce::Graphics& g, Rectangle<float> area)
        {
            juce::Random random (16);
            const auto tint = [&] (float strength)
            {
                const float v = random.nextFloat() - 0.5f;
                g.setColour ((v > 0.0f ? juce::Colours::white : juce::Colours::black).withAlpha (std::abs (v) * strength));
            };

            constexpr float kRow = 0.8f;

            for (float y = area.getY(); y < area.getBottom(); y += kRow)
            {
                tint (0.15f);
                g.fillRect (area.getX(), y, area.getWidth(), kRow);

                for (int i = 0; i < 6; ++i)
                {
                    const float length = 40.0f + random.nextFloat() * 260.0f;
                    const float x = area.getX() - length * 0.5f + random.nextFloat() * area.getWidth();
                    tint (0.16f);
                    g.fillRect (x, y, length, kRow * 0.75f);
                }
            }

            juce::ColourGradient light (juce::Colours::white.withAlpha (0.09f), area.getCentreX(), area.getY(),
                                        juce::Colours::transparentWhite, area.getCentreX(), area.getY() + area.getHeight() * 0.8f, false);
            g.setGradientFill (light);
            g.fillRect (area);
        }

        // Panneau plat : ombre, fond, liseré.
        void plate (juce::Graphics& g, Rectangle<float> r, float corner, Colour fill, Colour edge)
        {
            juce::Path shape;
            shape.addRoundedRectangle (r, corner);
            juce::DropShadow (juce::Colours::black.withAlpha (0.6f), 8, { 1, 3 }).drawForPath (g, shape);
            g.setColour (fill);
            g.fillPath (shape);
            g.setColour (edge);
            g.strokePath (shape, juce::PathStrokeType (1.0f));
        }
    }

    bool hardwareSkin() noexcept { return active; }

    Colour screenFill()
    {
        const auto accent = colours::accent;
        return Colour::fromHSV (accent.getHue(), accent.getSaturation() * 0.75f, 0.085f, 1.0f);
    }

    ScopedHardwareSkin::ScopedHardwareSkin()
        : wasActive (active), teal (colours::teal), ink (colours::lcdInk), back (grid::lcdBack)
    {
        active = true;
        colours::teal = colours::accent;
        colours::lcdInk = colours::label;
        grid::lcdBack = screenFill();
    }

    ScopedHardwareSkin::~ScopedHardwareSkin()
    {
        active = wasActive;
        colours::teal = teal;
        colours::lcdInk = ink;
        grid::lcdBack = back;
    }

    void skinBody (juce::Graphics& g, Rectangle<float> body)
    {
        const juce::SharedResourcePointer<PanelAssets> assets;
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);

        g.setColour (colours::lightMetal ? kPanelLight : kPanelBase);
        g.fillRect (body);
        brush (g, body);
        g.setOpacity (1.0f);

        const float screw = 40.0f;

        for (const auto& at : kScrews)
            g.drawImage (assets->hwScrew, Rectangle<float> (screw, screw).withCentre ({ kContentLeft + at[0], at[1] }),
                         juce::RectanglePlacement::stretchToFit);

        g.drawImage (tintedLogo (assets->logo), { kContentLeft + hw::kLogoX, 14.0f, 300.0f * kAssetUnit, 90.0f * kAssetUnit },
                     juce::RectanglePlacement::stretchToFit);

        if (assets->dafonk != nullptr)
            assets->dafonk->drawWithin (g, hw::kDafonk.translated (kContentLeft, 0.0f), juce::RectanglePlacement::centred, 1.0f);
    }

    void skinLed (juce::Graphics& g, juce::Point<float> centre, float radius, Colour colour, bool on)
    {
        const auto dot = Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (centre);

        if (on) // halo
            for (int i = 3; i >= 1; --i)
            {
                g.setColour (colour.withAlpha (0.12f));
                g.fillEllipse (dot.expanded (radius * 0.45f * (float) i));
            }

        g.setColour (juce::Colours::black.withAlpha (0.85f));
        g.fillEllipse (dot.expanded (1.0f));
        g.setColour (on ? colour.brighter (0.15f) : colour.withMultipliedSaturation (0.55f).withBrightness (0.2f));
        g.fillEllipse (dot);
    }

    void skinKnobCap (juce::Graphics& g, Rectangle<float> r, float value)
    {
        const float d = r.getWidth();
        const auto area = Rectangle<float> (d * 116.0f / 52.0f, d * 116.0f / 52.0f).withCentre (r.getCentre());

        drawSprite (g, area, 0.0f, kSkinKnobSprite, 0, [] (juce::Graphics& s, Rectangle<float> a)
        {
            const juce::SharedResourcePointer<PanelAssets> assets;
            s.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
            s.drawImage (colours::lightMetal ? assets->hwKnobLight : assets->hwKnob, a, juce::RectanglePlacement::stretchToFit);
        });

        // Le repère, sur le chapeau.
        const float angle = juce::degreesToRadians (-135.0f + 270.0f * juce::jlimit (0.0f, 1.0f, value));
        const float cap = d * 28.0f / 52.0f * 0.66f;
        const auto centre = r.getCentre().translated (0.0f, -d * 28.0f / 52.0f * 0.17f);
        const juce::Point<float> way (std::sin (angle), -std::cos (angle));
        juce::Path mark;
        mark.startNewSubPath (centre + way * (cap * 0.34f));
        mark.lineTo (centre + way * (cap * 0.90f));
        g.setColour (colours::lightMetal ? colours::metalInk() : Colour (0xfff8f8f8));
        g.strokePath (mark, juce::PathStrokeType (juce::jmax (1.6f, 3.2f * d / 52.0f)));
    }

    void skinKnobTicks (juce::Graphics& g, Rectangle<float> r, float value)
    {
        const float d = r.getWidth();
        const auto centre = r.getCentre();
        const int lit = value < 0.0f ? -1 : juce::roundToInt (juce::jlimit (0.0f, 1.0f, value) * 10.0f);
        const float width = juce::jmax (1.4f, 2.4f * d / 52.0f);
        const auto lamp = colours::lightMetal ? colours::accent.withBrightness (juce::jmin (0.72f, colours::accent.getBrightness()))
                                              : colours::accent.brighter (0.25f);
        const auto rest = colours::lightMetal ? Colour (0xff85878d) : Colour (0xff80828a);

        for (int i = 0; i <= 10; ++i)
        {
            const float angle = juce::degreesToRadians (135.0f + 27.0f * (float) i);
            const juce::Point<float> way (std::cos (angle), std::sin (angle));
            const juce::Line<float> tick (centre + way * (d * 0.68f), centre + way * (d * 0.82f));

            if (i <= lit)
            {
                g.setColour (colours::accent.withAlpha (0.28f));
                g.drawLine (tick, width * 2.6f);
            }

            g.setColour (i <= lit ? lamp : rest);
            g.drawLine (tick, width);
        }
    }

    void skinFader (juce::Graphics& g, Rectangle<float> r, float value)
    {
        const juce::SharedResourcePointer<PanelAssets> assets;
        const float middle = r.getCentreY();

        for (int i = 0; i <= 16; ++i) // le milieu en rouge
        {
            const float x = r.getX() + 6.0f + (r.getWidth() - 12.0f) * (float) i / 16.0f;
            g.setColour (i == 8 ? colours::red : colours::metalLine());
            g.fillRect (x - 0.5f, middle - 16.0f, 1.0f, 9.0f);
            g.fillRect (x - 0.5f, middle + 7.0f, 1.0f, 9.0f);
        }

        g.setColour (Colour (0xff020202));
        g.fillRoundedRectangle (r.getX(), middle - 3.0f, r.getWidth(), 6.0f, 3.0f);

        const float x = r.getX() + juce::jlimit (0.0f, 1.0f, value) * r.getWidth();
        const juce::Graphics::ScopedSaveState state (g);
        draw9 (g, assets->hwFaderCap, { x - 11.0f, middle - 22.0f, 22.0f, 44.0f }, kSkinKeySlice);
    }

    void skinWell (juce::Graphics& g, Rectangle<float> r) { plate (g, r, 10.0f, Colour (0xff070708), kEdge); }

    void skinGlass (juce::Graphics& g, Rectangle<float> r, Colour border)
    {
        const auto state = (juce::int64) border.getARGB();

        drawSprite (g, r, 34.0f, kSkinGlassSprite, state, [border] (juce::Graphics& s, Rectangle<float> a)
        {
            const juce::SharedResourcePointer<PanelAssets> assets;
            s.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
            auto glass = a;

            if (a.getHeight() > 100.0f) // le grand écran et ses pareils : cadre en relief
            {
                draw9 (s, assets->hwBezel, a.expanded (8.0f), kSkinBezelSlice);
                glass = a.expanded (8.0f).reduced (12.0f);
                s.setColour (screenFill());
                s.fillRoundedRectangle (glass, 8.0f);
            }
            else
                plate (s, a, 6.0f, screenFill(), kEdge);

            if (border != colours::lcdBorder) // panneau actif, sélection : un liseré
            {
                s.setColour (border.withAlpha (0.85f));
                s.drawRoundedRectangle (glass.reduced (0.5f), 6.0f, 1.2f);
            }
        });
    }
}
