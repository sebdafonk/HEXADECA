#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>

// Images du pack graphique (DecaTrack_assets, voir son README), embarquées dans le plugin.
// Détenues par la vue tant qu'une fenêtre est ouverte : juce::SharedResourcePointer<PanelAssets>.
namespace decatrack::ui
{
    // Unités de référence par pixel « 1x » des assets (la maquette est 1,551 fois l'espace de référence).
    inline constexpr float kAssetUnit = 1.0f / 1.551f;

    // Marges d'ombre et insets 9-slice d'une image, en pixels 1x (insets mesurés depuis le bord de l'image).
    struct Slice
    {
        int padL, padT, padR, padB;
        int insL, insT, insR, insB;
    };

    inline constexpr Slice kButtonSlice { 16, 10, 34, 44, 28, 22, 46, 56 };
    inline constexpr Slice kBezelSlice  { 16, 12, 42, 48, 30, 26, 56, 62 };
    inline constexpr Slice kGlassSlice  { 0, 0, 0, 0, 16, 16, 16, 16 };
    inline constexpr Slice kFieldSlice  { 14, 14, 14, 14, 22, 22, 22, 22 };
    inline constexpr Slice kWellSlice   { 8, 8, 8, 8, 20, 20, 20, 20 };
    inline constexpr Slice kFrameSlice  { 4, 4, 12, 14, 12, 12, 20, 22 };
    inline constexpr Slice kHeaderSlice { 2, 2, 10, 12, 6, 0, 14, 0 };

    // Pièces en relief de la façade matérielle (tools/ihm/make_hw_assets.py).
    inline constexpr Slice kSkinKeySlice   { 12, 8, 20, 28, 28, 24, 36, 46 };
    inline constexpr Slice kSkinBezelSlice { 30, 24, 44, 56, 60, 54, 74, 86 };

    struct PanelAssets
    {
        PanelAssets();

        // Images « 2x », sauf les deux filmstrips des encodeurs (1x, 128 px par image).
        juce::Image buttonCap, buttonDown, padOff, padOn, padTeal;
        juce::Image ledOff, ledTeal, ledRed, ledAccent;
        juce::Image bezel, glass, scanlines, fieldOff, fieldOn, well, frameOutline, frameBar;
        juce::Image faderCap, faderTrack, screw, logo, grain, lighting;
        juce::Image knobBody, knobTicks;
        juce::Image hwKey, hwKeyDown, hwPad, hwKnob, hwKeyLight, hwKeyDownLight, hwPadLight, hwKnobLight, hwScrew, hwFaderCap, hwBezel;
        std::unique_ptr<juce::Drawable> iconRecord, iconPlay, iconStop;
        std::unique_ptr<juce::Drawable> dafonk; // logo DAFONK, toujours dans ses couleurs

        void tint(); // repeint les images chaudes du pack à la couleur d'accent

    private:
        juce::Image padSource, ledSource, ledOffSource, ticksSource; // telles que dessinées, en ambre
        juce::Colour tinted { 0 };
    };

    // Change la couleur d'accent et repeint les images du pack. Assez claire pour rester lisible.
    void setAccent (juce::Colour);
    void setLightMetal (bool light); // aluminium clair, textes noirs (PanelRenderer.h, colours::lightMetal)

    // Dessine l'image « 2x » découpée en neuf sur le widget (en unités de référence), ombres comprises.
    void draw9 (juce::Graphics&, const juce::Image&, juce::Rectangle<float> widget, const Slice&);
}
