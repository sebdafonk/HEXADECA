#pragma once

#include "../model/SampleSetup.h"
#include "../render/AudioBuffer.h"

#include <cstdint>
#include <string>
#include <vector>

namespace decatrack::session
{
    // Slices placées sur les transitoires d'un sample (réglage TRES de la page SETUP). Thread
    // message seulement : analyse du fichier décodé entier, sans contrainte temps réel.
    //
    // Détection : niveau (énergie de tous les canaux, en dB) par fenêtres de kTransientHopSeconds ;
    // un transitoire est une montée d'au moins thresholdDb par rapport au plus bas des deux fenêtres
    // précédentes, dans les kTransientFloorDb sous la crête du sample (le bruit de fond ne déclenche
    // rien). Le début d'un sample non silencieux compte comme une montée depuis le silence. Après
    // un transitoire, rien pendant kTransientMinGapSeconds. Plus le seuil est haut, moins il y a de
    // slices. Position : la première trame qui dépasse le quart de la crête locale, reculée au
    // passage par zéro le plus proche (1 ms). Au-delà de kMaxSlices transitoires, les plus forts
    // montées sont gardées.
    inline constexpr double kTransientHopSeconds = 0.005;
    inline constexpr double kTransientMinGapSeconds = 0.06;
    inline constexpr float kTransientFloorDb = 50.0f;

    // Trames des transitoires, croissantes (au plus kMaxSlices). thresholdDb <= 0 : aucun.
    std::vector<std::int64_t> detectTransients (const render::MultiChannelBuffer& audio, double sampleRate, float thresholdDb);

    // Remplace les slices par une slice par transitoire (du transitoire au suivant, la dernière
    // jusqu'à la fin) et retient le seuil. thresholdDb <= 0 (OFF) : plus aucune slice. Aucun
    // transitoire trouvé : aucune slice, seuil gardé. Renvoie le nombre de slices.
    int applyTransientSlices (model::SampleSetup& setup, const render::MultiChannelBuffer& audio,
                              double sampleRate, float thresholdDb);

    // Encodeur TRES : position 0..1 <-> seuil. Tout en bas (< kTransientKnobOff) : OFF ; ensuite de
    // kMinTransientDb à kMaxTransientDb, au demi-dB.
    inline constexpr float kTransientKnobOff = 0.02f;
    float transientDbToKnob (float db) noexcept;
    float knobToTransientDb (float position) noexcept;
    std::string formatTransientDb (float db); // "OFF", "6.0dB"
}
