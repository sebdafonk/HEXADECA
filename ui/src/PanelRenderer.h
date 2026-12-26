#pragma once

#include "PanelLayout.h"

#include <array>
#include <vector>

namespace decatrack::ui
{
    namespace colours
    {
        inline const juce::Colour silk   { 0xff9a9da3 }; // sérigraphie
        inline const juce::Colour label  { 0xffe9e6de };
        // La couleur d'accent, choisie dans le menu SKIN (violet du logo au départ) : lue à chaque dessin,
        // changée par ui::setAccent (PanelAssets.h), sur le thread message.
        inline juce::Colour accent { 0xff9b6cff };
        // teal et lcdInk : l'habillage de la façade les remplace (PanelSkin.h). lock : toujours turquoise.
        inline juce::Colour teal { 0xff4fe0c4 };
        inline const juce::Colour lock { 0xff4fe0c4 };
        inline const juce::Colour red    { 0xffff3b4e };
        inline const juce::Colour trigless { 0xff7be25a }; // trigless trig (2d)
        inline const juce::Colour oneShot  { 0xffffd93d }; // trig one-shot
        inline juce::Colour lcdInk { 0xffbff6e6 };
        inline const juce::Colour lcdBorder { 0xff2c3034 }; // écran sans liseré

        // Menu SKIN, « Light aluminium » : fond, touches, pads et encodeurs gris clair ; ce qui est écrit sur le métal
        // passe en noir. Les écrans et la cuvette des pads restent sombres (label, silk). Changé par ui::setLightMetal.
        inline bool lightMetal = false;
        inline juce::Colour metalInk() { return lightMetal ? juce::Colour (0xff101114) : label; }
        inline juce::Colour metalSilk() { return lightMetal ? juce::Colour (0xff26282c) : silk; }
        inline juce::Colour metalLine() { return juce::Colour (lightMetal ? 0xff4a4c52 : 0xff82848a); } // traits, graduations
        // Repère blanc posé sur une touche ou un pad (trig allumé, pas joué).
        inline juce::Colour metalMark() { return lightMetal ? metalInk() : juce::Colours::white; }
        // Lettre du clavier sur une touche ou un pad.
        inline juce::Colour metalLetter() { return lightMetal ? metalInk() : accent; }
        // Texte de couleur sur le métal : assombri sur le gris clair.
        inline juce::Colour onMetal (juce::Colour c) { return lightMetal ? c.withBrightness (juce::jmin (0.42f, c.getBrightness())) : c; }
    }

    struct KeyLook
    {
        juce::Colour light = colours::accent;
        float glow = 0.0f;       // 0 = éteint, 1 = allumé
        bool pressed = false;
        bool playhead = false;   // contour blanc du pas en cours
        bool dim = false;        // pas au-delà de la longueur de la piste
        bool locked = false;     // pas avec des p-locks : petit point
        bool selected = false;   // pas sélectionné pour les p-locks : contour turquoise
    };

    // État d'une piste, montré sur sa ligne.
    enum class TrackState { Stopped, Playing, Recording, Overdubbing };

    // Ce que montrent les panneaux de la piste choisie (rempli par l'éditeur).
    struct ScreenInfo
    {
        std::array<juce::String, kNumParams> paramNames;
        std::array<juce::String, kNumParams> paramLongNames; // façade : "DECAY" pour "DEC" ; vide : le nom court
        std::array<juce::String, kNumParams> paramValues;
        std::array<float, kNumParams> knobs {};      // position 0..1 (barre)
        std::array<bool, kNumParams> active {};      // encodeur relié à un paramètre
        std::array<bool, kNumParams> locked {};      // valeur verrouillée sur le pas sélectionné

        juce::String slotText;                       // "FLEX 01", "-- vide --"
        juce::String fileName;
        juce::String sampleState;                    // état du chargement, erreur, ou invite
        std::vector<float> overview;                 // crêtes 0..1 (vide : pas de forme d'onde)
        juce::StringArray slotList;                  // mode SLOTS : 16 slots, remplace la forme d'onde
        int slotCurrent = -1;                        // entrée de slotList choisie, -1 : sur une autre page
        juce::String liveTitle;                      // machine sans sample (module 2.10) : remplace la forme d'onde
        juce::StringArray liveLines;
        bool liveWave = false;                       // Pickup : overview = boucle ou enregistrement en cours, playheads = lecture
        bool liveRecording = false;                  // ... en train d'enregistrer (forme rouge, trait au bout)
        float start = 0.0f;                          // zone jouée, 0..1 du sample
        float length = 1.0f;
        std::vector<std::pair<float, float>> sliceZones; // début et fin de chaque slice, 0..1
        bool sliceEdit = false;                      // éditeur de slices : repère et point de boucle
        float marker = -1.0f;
        float viewStart = 0.0f, viewLength = 1.0f;   // éditeur de slices : partie du sample montrée
        float loopMark = -1.0f;
        std::vector<std::pair<float, bool>> playheads; // têtes de lecture : position 0..1, vers l'arrière
        float trimStart = 0.0f, trimEnd = 1.0f, trimLoop = -1.0f; // éditeur de sample : repères S, E, L du trim
        float selFrom = -1.0f, selTo = -1.0f;        // page EDIT : sélection (< 0 : aucune)
        int slice = -1;                              // slice jouée, -1 : aucune
        int sliceLast = -1;                          // dernière slice jouée (SLEN), -1 : slice seule
        std::vector<float> lfoShape;                 // pages LFO1..3 : forme (-1..+1 par point) ; DESIGN : les marches
        bool designEdit = false;                     // page DESIGN : lfoShape = forme dessinée, éditable à la souris

        juce::String prompt;                         // mode BANK / PTN / PART / ARR des touches de pas

        // Machine MIDI : l'accord de la piste (notes MIDI), la sequence de l'arpegiateur et la gamme.
        bool midi = false;
        std::vector<int> chord;
        std::array<int, 16> arpOffsets {};
        unsigned arpMask = 0xFFFF;
        int arpLength = 16;
        juce::String midiChannel;                    // "CH 1", "OFF"
        juce::String arpText;                        // "UP  SPD 6  2OCT"
        juce::String scaleText;                      // "MAJ C", "OFF"
    };

    // Vu-mètre vertical : level = crête affichée (0..1 de la hauteur), clip = voyant de dépassement.
    void drawMeter (juce::Graphics&, juce::Rectangle<float> bounds, float level, bool clip);

    void drawBody (juce::Graphics&, bool frames = true); // frames : les cadres titrés de la grille
    void drawKey (juce::Graphics&, const Control&, const KeyLook&);
    void drawKnob (juce::Graphics&, const Control&, float value);
    void drawFader (juce::Graphics&, const Control&, float value);
    void drawLed (juce::Graphics&, juce::Point<float> centre, float radius, juce::Colour, bool on);
    void drawWell (juce::Graphics&, juce::Rectangle<float> bounds);                    // creux du châssis
    void drawGlass (juce::Graphics&, juce::Rectangle<float> bounds, juce::Colour border); // fenêtre LCD
    void drawField (juce::Graphics&, juce::Rectangle<float> bounds, bool on);             // nom d'une piste
    void drawPad (juce::Graphics&, juce::Rectangle<float> bounds, juce::Colour light, float lit); // pas (PanelKeys.cpp)
    void drawKnobCap (juce::Graphics&, juce::Rectangle<float> bounds, float value);    // sans arc ni nom (PanelKnob.cpp)
    void drawKnobArc (juce::Graphics&, juce::Rectangle<float> bounds, float value); // graduations
    // Potentiomètre à l'écran (cases de réglage de la façade) : cadran de 270 degrés, arc de la valeur, aiguille.
    // signedValue : l'arc part du milieu (hauteur, pan, gains).
    void drawDial (juce::Graphics&, juce::Rectangle<float> bounds, float position, bool signedValue, juce::Colour colour,
                   juce::Colour ink);

    // Machine MIDI : clavier de trois à cinq octaves, les touches de l'accord allumées (InspectorMidiCurves.cpp).
    void drawChordKeyboard (juce::Graphics&, juce::Rectangle<float> area, const std::vector<int>& lit);

    void drawLfoShape (juce::Graphics&, juce::Rectangle<float> area, const ScreenInfo&); // PanelLfo.cpp
    void drawSliceMarks (juce::Graphics&, juce::Rectangle<float> area, const ScreenInfo&); // PanelLive.cpp
    void drawPlayheads (juce::Graphics&, juce::Rectangle<float> area, const ScreenInfo&);
    void drawLiveWave (juce::Graphics&, juce::Rectangle<float> area, const ScreenInfo&); // Pickup : forme d'onde, tête, sens (PanelLfo.cpp)  // PanelLfo.cpp
}
