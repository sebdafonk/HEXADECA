#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Couleurs du mode « Octatrack behaviour » : fixes, quels que soient la couleur d'accent et
// l'aluminium choisis au menu SKIN, pour que le mode se voie toujours.
namespace decatrack::ui::octa
{
    inline const juce::Colour red { 0xffff2e5b };    // voyant, cadre de l'écran, piste non conforme
    inline const juce::Colour blue { 0xff66c7ff };   // pistes MIDI
    inline const juce::Colour warn { 0xffffd814 };   // « n TO FIX »
    inline const juce::Colour redBack { 0xff451522 }; // bandeau et ligne choisie, sur l'écran
    inline const juce::Colour darkInk { 0xff0d0f12 }; // texte sur un fond vif
}
