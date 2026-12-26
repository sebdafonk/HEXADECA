#include "PanelAssets.h"
#include "PanelRenderer.h"

#include <BinaryData.h>

namespace decatrack::ui
{
    namespace
    {
        juce::Image load (const void* data, int size)
        {
            return juce::ImageFileFormat::loadFrom (data, (size_t) size);
        }

        std::unique_ptr<juce::Drawable> icon (const void* data, int size)
        {
            return juce::Drawable::createFromImageData (data, (size_t) size);
        }

        // Le pack est dessiné en ambre et en orange : ses pixels chauds sont repeints à la teinte voulue
        // (0..1), au chargement. Les gris et le bois ne passent pas par ici.
        juce::Image recoloured (juce::Image image, float hue, float saturation, float brightness)
        {
            image.duplicateIfShared();
            const juce::Image::BitmapData pixels (image, juce::Image::BitmapData::readWrite);

            for (int y = 0; y < image.getHeight(); ++y)
                for (int x = 0; x < image.getWidth(); ++x)
                {
                    const auto c = pixels.getPixelColour (x, y);
                    float h = 0.0f, s = 0.0f, v = 0.0f;
                    c.getHSB (h, s, v);

                    if (s > 0.15f && (h < 0.17f || h > 0.95f))
                        pixels.setPixelColour (x, y, juce::Colour::fromHSV (hue, juce::jmin (1.0f, s * saturation), v * brightness,
                                                                     c.getFloatAlpha()));
                }

            return image;
        }

        const juce::Colour kPackAmber { 0xffffab45 };

        // L'ambre du pack amené à la couleur d'accent : sa teinte, sa saturation et sa luminosité en
        // proportion. L'ambre lui-même garde les images telles quelles.
        juce::Image accentOf (const juce::Image& amber)
        {
            const auto accent = colours::accent;

            if (accent == kPackAmber)
                return amber;

            return recoloured (amber, accent.getHue(), accent.getSaturation() / kPackAmber.getSaturation(), accent.getBrightness());
        }

        juce::Image redOf (const juce::Image& orange) { return recoloured (orange, 0.985f, 1.0f, 1.0f); }

        // Le pad du pack est ambre ; les trigs Lock le veulent turquoise : canaux permutés.
        juce::Image tealOf (const juce::Image& amber)
        {
            auto image = amber.createCopy();
            const juce::Image::BitmapData pixels (image, juce::Image::BitmapData::readWrite);

            for (int y = 0; y < image.getHeight(); ++y)
                for (int x = 0; x < image.getWidth(); ++x)
                {
                    const auto c = pixels.getPixelColour (x, y);
                    const float r = c.getFloatRed(), g = c.getFloatGreen(), b = c.getFloatBlue();
                    pixels.setPixelColour (x, y, juce::Colour::fromFloatRGBA (b, juce::jmin (1.0f, r * 0.9f),
                                                                              juce::jmin (1.0f, r * 0.4f + g * 0.5f),
                                                                              c.getFloatAlpha()));
                }

            return image;
        }
    }

#define DECATRACK_IMAGE(name) load (BinaryData::name, BinaryData::name##Size)

    PanelAssets::PanelAssets()
    {
        buttonCap    = DECATRACK_IMAGE (button_cap_png);
        buttonDown   = DECATRACK_IMAGE (button_cap_down_png);
        padOff       = DECATRACK_IMAGE (pad_off_png);
        padSource    = DECATRACK_IMAGE (pad_on_png);
        padTeal      = tealOf (padSource);
        ledOffSource = DECATRACK_IMAGE (led_off_png);
        ledTeal      = DECATRACK_IMAGE (led_teal_png);
        ledRed       = redOf (DECATRACK_IMAGE (led_orange_png));
        ledSource    = DECATRACK_IMAGE (led_amber_png);
        bezel        = DECATRACK_IMAGE (lcd_bezel_png);
        glass        = DECATRACK_IMAGE (lcd_glass_png);
        scanlines    = DECATRACK_IMAGE (lcd_scanlines_tile_png);
        fieldOff     = DECATRACK_IMAGE (field_off_png);
        fieldOn      = DECATRACK_IMAGE (field_on_png);
        well         = DECATRACK_IMAGE (well_panel_png);
        frameOutline = DECATRACK_IMAGE (frame_outline_png);
        frameBar     = DECATRACK_IMAGE (frame_header_bar_png);
        faderCap     = DECATRACK_IMAGE (fader_cap_png);
        faderTrack   = DECATRACK_IMAGE (fader_track_png);
        screw        = DECATRACK_IMAGE (screw_png);
        logo         = DECATRACK_IMAGE (logo_png);
        grain        = DECATRACK_IMAGE (panel_grain_tile_png);
        lighting     = DECATRACK_IMAGE (panel_lighting_overlay_png);
        knobBody     = DECATRACK_IMAGE (knob_body_filmstrip_png);
        ticksSource  = DECATRACK_IMAGE (knob_ticks_filmstrip_png);
        hwKey        = DECATRACK_IMAGE (hw_key_png);
        hwKeyDown    = DECATRACK_IMAGE (hw_key_down_png);
        hwPad        = DECATRACK_IMAGE (hw_pad_png);
        hwKnob       = DECATRACK_IMAGE (hw_knob_png);
        hwKeyLight     = DECATRACK_IMAGE (hw_key_light_png);
        hwKeyDownLight = DECATRACK_IMAGE (hw_key_down_light_png);
        hwPadLight     = DECATRACK_IMAGE (hw_pad_light_png);
        hwKnobLight    = DECATRACK_IMAGE (hw_knob_light_png);
        hwScrew      = DECATRACK_IMAGE (hw_screw_png);
        hwFaderCap   = DECATRACK_IMAGE (hw_fader_cap_png);
        hwBezel      = DECATRACK_IMAGE (hw_bezel_png);
        iconRecord   = icon (BinaryData::icon_copy_circle_svg, BinaryData::icon_copy_circle_svgSize);
        iconPlay     = icon (BinaryData::icon_play_svg, BinaryData::icon_play_svgSize);
        iconStop     = icon (BinaryData::icon_stop_svg, BinaryData::icon_stop_svgSize);
        dafonk       = icon (BinaryData::dafonk_icon_svg, BinaryData::dafonk_icon_svgSize);
        tint();
    }

    void PanelAssets::tint()
    {
        if (tinted == colours::accent)
            return;

        tinted = colours::accent;
        padOn = accentOf (padSource);
        ledAccent = accentOf (ledSource);
        ledOff = accentOf (ledOffSource);
        knobTicks = accentOf (ticksSource);
    }

    void setAccent (juce::Colour colour)
    {
        colours::accent = colour.withAlpha (1.0f).withBrightness (juce::jmax (0.55f, colour.getBrightness()));

        if (auto assets = juce::SharedResourcePointer<PanelAssets>::getSharedObjectWithoutCreating())
            (*assets)->tint();
    }

    void setLightMetal (bool light) { colours::lightMetal = light; }

#undef DECATRACK_IMAGE

    void draw9 (juce::Graphics& g, const juce::Image& image, juce::Rectangle<float> widget, const Slice& s)
    {
        // Composé à la résolution de l'image (entiers exacts, sans joints), puis posé d'un bloc.
        const int width = juce::jmax (1, juce::roundToInt (widget.getWidth() / kAssetUnit)) + s.padL + s.padR;
        const int height = juce::jmax (1, juce::roundToInt (widget.getHeight() / kAssetUnit)) + s.padT + s.padB;
        juce::Image composed (juce::Image::ARGB, width * 2, height * 2, true);

        {
            juce::Graphics c (composed);
            c.setImageResamplingQuality (juce::Graphics::highResamplingQuality);

            // Sur un petit widget, les bords sont réduits pour tenir.
            const float fx = s.insL + s.insR > width ? (float) width / (float) (s.insL + s.insR) : 1.0f;
            const float fy = s.insT + s.insB > height ? (float) height / (float) (s.insT + s.insB) : 1.0f;
            const int dx[] = { 0, juce::roundToInt ((float) s.insL * fx) * 2,
                               (width - juce::roundToInt ((float) s.insR * fx)) * 2, width * 2 };
            const int dy[] = { 0, juce::roundToInt ((float) s.insT * fy) * 2,
                               (height - juce::roundToInt ((float) s.insB * fy)) * 2, height * 2 };
            const int sx[] = { 0, s.insL * 2, image.getWidth() - s.insR * 2, image.getWidth() };
            const int sy[] = { 0, s.insT * 2, image.getHeight() - s.insB * 2, image.getHeight() };

            for (int j = 0; j < 3; ++j)
                for (int i = 0; i < 3; ++i)
                    if (dx[i + 1] > dx[i] && dy[j + 1] > dy[j] && sx[i + 1] > sx[i] && sy[j + 1] > sy[j])
                        c.drawImage (image, dx[i], dy[j], dx[i + 1] - dx[i], dy[j + 1] - dy[j],
                                     sx[i], sy[j], sx[i + 1] - sx[i], sy[j + 1] - sy[j]);
        }

        const juce::Graphics::ScopedSaveState state (g);
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.setOpacity (1.0f);
        g.drawImage (composed, { widget.getX() - (float) s.padL * kAssetUnit, widget.getY() - (float) s.padT * kAssetUnit,
                                 (float) width * kAssetUnit, (float) height * kAssetUnit },
                     juce::RectanglePlacement::stretchToFit);
    }
}
