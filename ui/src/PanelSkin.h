#pragma once

#include "PanelRenderer.h"

// Habillage de la façade matérielle : aluminium brossé, pièces en relief (DecaTrack_assets/hw, fabriquées
// par tools/ihm/make_hw_assets.py), écrans à la teinte de l'accent. Il est actif tant qu'un
// ScopedHardwareSkin existe : les fonctions de PanelRenderer.h dessinent alors avec lui. La grille garde
// le sien. Thread message.
namespace decatrack::ui
{
    bool hardwareSkin() noexcept;

    // Active l'habillage et met les couleurs des écrans (turquoise -> accent, encre chaude) ; les rend à
    // la fin. S'emboîte sans dommage.
    class ScopedHardwareSkin
    {
    public:
        ScopedHardwareSkin();
        ~ScopedHardwareSkin();

        ScopedHardwareSkin (const ScopedHardwareSkin&) = delete;
        ScopedHardwareSkin& operator= (const ScopedHardwareSkin&) = delete;

    private:
        bool wasActive;
        juce::Colour teal, ink, back;
    };

    juce::Colour screenFill(); // fond des écrans : l'accent très assombri

    void skinBody (juce::Graphics&, juce::Rectangle<float> body);
    void skinKey (juce::Graphics&, const Control&, const KeyLook&);
    void skinLed (juce::Graphics&, juce::Point<float> centre, float radius, juce::Colour, bool on);
    void skinPad (juce::Graphics&, juce::Rectangle<float>, juce::Colour light, float lit);
    void skinKnobCap (juce::Graphics&, juce::Rectangle<float>, float value);
    void skinKnobTicks (juce::Graphics&, juce::Rectangle<float>, float value); // value < 0 : toutes éteintes
    void skinFader (juce::Graphics&, juce::Rectangle<float>, float value);
    void skinWell (juce::Graphics&, juce::Rectangle<float>);
    void skinGlass (juce::Graphics&, juce::Rectangle<float>, juce::Colour border);
}
