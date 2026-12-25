#pragma once

#include "Part.h"

#include <array>
#include <bitset>

// Son d'une piste après les scènes du crossfader (module 2.7). Tous threads, sans allocation.
//
// Un paramètre verrouillé par la scène d'au moins un côté vaut un mélange des deux côtés à la
// position du crossfader (0 = A, 1 = B) ; un côté qui ne le verrouille pas (ou coupé) vaut la valeur
// de la part. Les p-locks des pas passent avant : ils sont appliqués par-dessus ce son.
namespace decatrack::model
{
    using ParamMask = std::bitset<kNumTrackParams>;
    using SceneMutes = std::array<bool, kNumSceneSides>;

    // Scènes en vigueur sur A et B ; nullptr : côté coupé.
    struct SceneSides
    {
        const Scene* a = nullptr;
        const Scene* b = nullptr;

        bool uses (int track) const noexcept
        {
            return (a != nullptr && a->usesTrack (track)) || (b != nullptr && b->usesTrack (track));
        }
    };

    SceneSides activeScenes (const Part& part, const SceneMutes& muted) noexcept;

    // Paramètres de la piste verrouillés par l'un des deux côtés.
    ParamMask sceneParams (const SceneSides& sides, int track) noexcept;

    // Valeur d'un paramètre de la piste à la position donnée (valeur de la part sans lock de scène).
    // base : part.track (track). Si le type d'un slot d'effet diffère d'un côté à l'autre, ses
    // réglages A..F basculent avec lui à mi-course (leur sens dépend du type).
    float morphedParam (const TrackSound& base, const SceneSides& sides, int track, ParamId id, float position) noexcept;

    // Applique les scènes au son (au départ part.track (track)). false : aucune scène ne touche la
    // piste, son inchangé.
    bool morphSound (const SceneSides& sides, int track, float position, TrackSound& sound) noexcept;
}
