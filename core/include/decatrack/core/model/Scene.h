#pragma once

#include "Params.h"
#include "../Constants.h"

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

// Scènes et crossfader (module 2.7). Une part porte kNumScenes scènes et dit laquelle est posée sur
// chaque côté (A, B) du crossfader. Une scène verrouille des paramètres de part, piste par piste.
// La position du crossfader et la coupure d'un côté sont des réglages de jeu du projet (Project).
namespace decatrack::model
{
    inline constexpr int kNumScenes = 16;
    inline constexpr int kNumSceneSides = 2;
    inline constexpr int kSceneSideA = 0;
    inline constexpr int kSceneSideB = 1;

    // Scènes posées sur A et B dans une part neuve (1 et 9, comme les deux moitiés de la liste).
    inline constexpr std::array<int, kNumSceneSides> kDefaultSideScene { 0, kNumScenes / 2 };

    struct SceneLock
    {
        std::uint8_t track = 0;
        ParamId param = ParamId::Pitch;
        float value = 0.0f;

        bool operator== (const SceneLock&) const = default;
    };

    constexpr bool isValidScene (int scene) noexcept { return scene >= 0 && scene < kNumScenes; }
    constexpr bool isValidSceneSide (int side) noexcept { return side >= 0 && side < kNumSceneSides; }

    // Locks d'une scène, triés par (piste, paramètre), sans doublon.
    struct Scene
    {
        std::vector<SceneLock> locks;

        bool empty() const noexcept { return locks.empty(); }
        const SceneLock* find (int track, ParamId param) const noexcept; // lecture : sans allocation
        bool usesTrack (int track) const noexcept;

        // Écriture (thread message). Piste ou paramètre invalide : rien. Valeur bornée par clampParam.
        bool set (int track, ParamId param, float value); // true si changement
        bool remove (int track, ParamId param);           // true si un lock a été enlevé
        bool removeTrack (int track);                     // true si au moins un lock a été enlevé

        bool operator== (const Scene&) const = default;
    };

    // Paramètre à valeurs discrètes (type, forme, interrupteur...) : il ne s'interpole pas, il
    // bascule à mi-course du crossfader.
    bool isDiscreteParam (ParamId id) noexcept;

    // Valeur entre a (position 0) et b (position 1). Aux extrémités, a ou b exactement.
    float sceneBlend (ParamId id, float a, float b, float position) noexcept;
}
