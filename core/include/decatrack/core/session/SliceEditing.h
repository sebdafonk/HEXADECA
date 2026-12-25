#pragma once

#include "PatternEditing.h"
#include "../render/AudioBuffer.h"

#include <cstdint>

namespace decatrack::session
{
    // Édition des slices d'un sample (fonctions pures, thread message). Les positions sont des
    // fractions du sample ; index de slice à partir de 0.

    // Grille régulière convertie en slices libres (déjà libres ou sans slices : inchangé).
    model::SampleSetup withFreeSlices (const model::SampleSetup& setup);

    // Slice qui contient la position (la dernière commencée), ou -1.
    int sliceAt (const model::SampleSetup& setup, float position) noexcept;

    // Ajoute une slice à une position hors de toute slice : jusqu'à la slice suivante, sinon la fin.
    bool addSlice (model::SampleSetup& setup, float position);
    bool deleteSlice (model::SampleSetup& setup, int index);
    void deleteAllSlices (model::SampleSetup& setup);

    // Début et fin d'une slice (chevauchement permis). Renvoie son nouvel index (les slices restent
    // triées par début), ou -1.
    int setSliceBounds (model::SampleSetup& setup, int index, float start, float end);

    // Point de boucle d'une slice ; position hors de la slice : la boucle est enlevée.
    bool setSliceLoop (model::SampleSetup& setup, int index, float position);
    bool toggleSliceReverse (model::SampleSetup& setup, int index);
    bool setSliceGain (model::SampleSetup& setup, int index, float gain);

    // Grille de count slices égales (2..kMaxSlices).
    void createSliceGrid (model::SampleSetup& setup, int count);

    // ---- Analyse de l'audio (le fichier décodé en mémoire) -----------------------------------

    // Gain qui amène la crête de la slice à 0 dB (borné à kMaxSliceGain ; silence : 1).
    float normaliseGain (const render::MultiChannelBuffer& audio, float start, float end) noexcept;

    // Passage par zéro le plus proche (somme des canaux), à window trames près ; sinon frame.
    std::int64_t nearestZeroCrossing (const render::MultiChannelBuffer& audio, std::int64_t frame, std::int64_t window) noexcept;

    // Déplace débuts et fins des slices libres sur les passages par zéro proches.
    void alignSlicesToZeroCrossings (model::SampleSetup& setup, const render::MultiChannelBuffer& audio, std::int64_t window);

    // ---- Verrous automatiques -----------------------------------------------------------------

    // Verrouille Slice sur les trigs Sample de la piste dans le pattern : dans l'ordre (1, 2, ...,
    // puis reboucle) ou au hasard (graine). Renvoie le nombre de trigs verrouillés.
    int lockSlicesInOrder (model::Project& project, PatternRef ref, int track, int numSlices);
    int lockSlicesRandomly (model::Project& project, PatternRef ref, int track, int numSlices, std::uint32_t seed);
}
