#pragma once

#include <decatrack/core/session/ControlMapping.h>
#include <decatrack/core/session/PatternEditing.h>
#include <juce_graphics/juce_graphics.h>

#include <vector>

namespace decatrack::ui
{
    // La fenêtre est décrite dans un espace de référence fixe, mis à l'échelle à l'affichage.
    inline constexpr float kBaseWidth  = 1332.0f;
    inline constexpr float kBaseHeight = 890.0f;

    // Les widgets sont placés dans la façade, avec une petite marge : leur abscisse 0 est ici.
    inline constexpr float kContentLeft = 16.0f;
    inline constexpr float kContentWidth = 1300.0f;

    // Façade -> fenêtre affichée à l'échelle donnée, et inversement.
    inline juce::Rectangle<float> toWindow (juce::Rectangle<float> r, float scale) noexcept
    {
        return r.translated (kContentLeft, 0.0f) * scale;
    }

    inline juce::Point<float> fromWindow (juce::Point<float> p, float scale) noexcept
    {
        return p / scale - juce::Point<float> (kContentLeft, 0.0f);
    }

    // Cadres des sections (façade), de haut en bas : réglages de la piste, bande de jeu, pistes et pas.
    inline const juce::Rectangle<float> kTransportFrame { 6.0f, 428.0f, 1288.0f, 90.0f };
    inline const juce::Rectangle<float> kEditorFrame    { 6.0f, 96.0f, 1288.0f, 324.0f };
    inline const juce::Rectangle<float> kSequencerFrame { 6.0f, 522.0f, 1288.0f, 344.0f };

    inline constexpr int kNumParams = session::kParamsPerPage; // encodeurs A..F
    inline constexpr int kNumSteps = session::kStepsPerPage;   // touches de pas (une page)
    // Grille et mixer : les pistes sont montrées par lots de 8 (touche T1-T8 / T9-T16).
    inline constexpr int kTracksPerGroup = 8;
    inline constexpr int kNumTrackGroups = (kNumTracks + kTracksPerGroup - 1) / kTracksPerGroup;

    // Index des encodeurs (Control::index pour ControlKind::Knob).
    inline constexpr int kKnobMaster = 0;
    inline constexpr int kKnobLevel  = 1;
    inline constexpr int kKnobFirstParam = 2; // A..F = 2..7
    inline constexpr int kKnobSend = kKnobFirstParam + kNumParams; // septième réglage (SEND, HCUT), après F (sans MIDI learn)

    enum class ControlKind { Key, Knob, Fader };
    enum class Icon { None, Record, Play, Stop, Up, Down, Left, Right, Heart };

    // Touches que le dessin ou le code doivent reconnaître.
    enum KeyId
    {
        kKeyLoopRec = 1,    // REC1 : recorder, ou looper d'une piste Pickup
        kKeyLoopStop = 2,   // REC2
        kKeyLoopClear = 3,  // REC3
        kKeyMidiExport = 4, // MIDI : glisser le pattern en .mid, clic : menu (module 2.13)
    };

    struct Control
    {
        ControlKind kind;
        juce::Rectangle<float> bounds;
        juce::String label;
        juce::String sub;      // libellé sous la touche
        int index = -1;
        Icon icon = Icon::None;
        bool added = false;    // bouton teinté en vert
    };

}
