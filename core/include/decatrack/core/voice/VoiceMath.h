#pragma once

#include <cstdint>

namespace decatrack::voice
{
    // Calculs de la voix, déterministes : seulement +, -, *, /, floor et ldexp (opérations IEEE
    // exactes ou correctement arrondies). Pas d'appel à exp, sin ou pow de la bibliothèque C, dont
    // le résultat peut changer d'un processeur à l'autre (choix SSE2 / FMA à l'exécution). Ainsi un
    // rendu donne les mêmes octets en Debug, en Release et sur toute machine x64.

    // Durée du fondu anti-clic : coupure par un nouveau trig, fin de zone, release minimale.
    inline constexpr double kDeclickSeconds = 0.002;

    // e^x par réduction (x = k ln 2 + r) et série de Taylor. Erreur relative < 1e-15.
    double deterministicExp (double x) noexcept;

    // sin x par série de Taylor, pour x dans [0, pi/2] (sin 0 = 0 exactement).
    double deterministicSin (double x) noexcept;

    // 2^(semitones / 12). Exact pour un nombre entier de demi-tons multiple de 12.
    double semitoneRatio (double semitones) noexcept;

    // Panoramique à puissance constante : gauche = cos, droite = sin de (pan + 1) pi / 4.
    // pan = -1 : (1, 0) ; 0 : (0.7071, 0.7071), -3 dB par côté ; +1 : (0, 1).
    struct PanGains
    {
        float left = 1.0f;
        float right = 1.0f;
    };

    PanGains constantPowerPan (float pan) noexcept;

    // Durée en ms -> nombre d'échantillons (arrondi au plus proche, jamais négatif).
    std::int64_t msToSamples (double milliseconds, double sampleRate) noexcept;

    // Interpolation d'Hermite 4 points (Catmull-Rom) entre x0 et x1, t dans [0, 1).
    // t = 0 rend exactement x0 : une note qui démarre sur une trame tombe pile sur sa valeur.
    inline float hermite (float xm1, float x0, float x1, float x2, float t) noexcept
    {
        const float c1 = 0.5f * (x1 - xm1);
        const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        return ((c3 * t + c2) * t + c1) * t + x0;
    }
}
