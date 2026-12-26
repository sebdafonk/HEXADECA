#pragma once

#include "PanelRenderer.h"

#include <juce_gui_basics/juce_gui_basics.h>

// Images en cache du dessin réaliste : les parties coûteuses (ombres, métal brossé, halos) sont
// peintes une fois à la résolution de l'écran, puis recopiées. juce::ImageCache les libère quand
// elles ne servent plus. Thread message.
namespace decatrack::ui
{
    // Identifiants des familles d'images.
    enum SpriteKind { kBodySprite = 1, kKeySprite, kPadSprite, kKnobSprite, kWellSprite, kGlassSprite, kFieldSprite, kTicksSprite,
                      kSkinKeySprite, kSkinPadSprite, kSkinKnobSprite, kSkinGlassSprite };

    // Dessine dans bounds élargi de margin l'image d'état (kind, state) ; paint la peint au besoin,
    // en coordonnées de bounds (origine en haut à gauche de bounds).
    template <typename Paint>
    void drawSprite (juce::Graphics& g, juce::Rectangle<float> bounds, float margin, int kind, juce::int64 state, Paint&& paint)
    {
        const float scale = juce::jlimit (0.5f, 4.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
        const auto outer = bounds.expanded (margin);
        const int width = juce::jmax (1, juce::roundToInt (outer.getWidth() * scale));
        const int height = juce::jmax (1, juce::roundToInt (outer.getHeight() * scale));

        juce::int64 hash = 0x4465636154726bLL;

        for (const juce::int64 part : { (juce::int64) kind, state, (juce::int64) width, (juce::int64) height,
                                        (juce::int64) colours::accent.getARGB(), (juce::int64) (colours::lightMetal ? 1 : 0) })
            hash = (juce::int64) ((juce::uint64) hash * 1000003u + (juce::uint64) part);

        auto image = juce::ImageCache::getFromHashCode (hash);

        if (image.isNull())
        {
            image = juce::Image (juce::Image::ARGB, width, height, true);
            {
                juce::Graphics inner (image);
                inner.addTransform (juce::AffineTransform::translation (margin, margin)
                                        .scaled ((float) width / outer.getWidth(), (float) height / outer.getHeight()));
                paint (inner, bounds.withZeroOrigin());
            }
            juce::ImageCache::addImageToCache (image, hash);
        }

        const juce::Graphics::ScopedSaveState state_ (g);
        g.setOpacity (1.0f); // drawImage prend l'opacité de la dernière couleur choisie
        g.drawImage (image, outer, juce::RectanglePlacement::stretchToFit);
    }
}
