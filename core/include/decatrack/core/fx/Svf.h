#pragma once

namespace decatrack::fx
{
    // Filtre à variables d'état (SVF) à intégrateurs trapézoïdaux (« TPT », topologie sans retard),
    // base du filtre et de l'EQ de piste (module 2.4). Stable quelle que soit la modulation de ses
    // coefficients, échantillon par échantillon : la coupure peut bouger à chaque échantillon.
    //
    // Calculs déterministes, comme les voix (voir voice/VoiceMath) : +, -, *, /, sqrt, et les
    // fonctions de VoiceMath, jamais tan, exp ni pow de la bibliothèque C. Le rendu est le même en
    // Debug, en Release et d'une machine à l'autre.

    // Fréquences bornées à [kMinFrequency, kMaxFrequencyRatio x fréquence d'échantillonnage].
    inline constexpr double kMinFrequency = 10.0;
    inline constexpr double kMaxFrequencyRatio = 0.45;

    // tan x pour x dans [0, 0.45 pi] (sin / cos par voice::deterministicSin).
    double deterministicTan (double x) noexcept;

    // 2^x, déterministe.
    double exp2Deterministic (double x) noexcept;

    // Gain linéaire d'un nombre de dB (0 dB = 1 exactement).
    double dbToGain (double db) noexcept;

    // g = tan (pi f / fs), f bornée comme ci-dessus.
    double svfG (double frequency, double sampleRate) noexcept;

    // Coefficients : g (fréquence), k (amortissement = 1 / Q) et sortie = m0 v0 + m1 v1 + m2 v2
    // (v0 : entrée, v1 : passe-bande, v2 : passe-bas).
    struct SvfCoefficients
    {
        double a1 = 1.0, a2 = 0.0, a3 = 0.0;
        double k = 2.0;
        double m0 = 1.0, m1 = 0.0, m2 = 0.0;

        void setCore (double g, double damping) noexcept
        {
            k = damping;
            a1 = 1.0 / (1.0 + g * (g + k));
            a2 = g * a1;
            a3 = g * a2;
        }
    };

    // EQ (formules de A. Simper, Cytomic) : A = 10^(dB / 40).
    SvfCoefficients bellCoefficients (double frequency, double gainDb, double q, double sampleRate) noexcept;
    SvfCoefficients lowShelfCoefficients (double frequency, double gainDb, double sampleRate) noexcept;
    SvfCoefficients highShelfCoefficients (double frequency, double gainDb, double sampleRate) noexcept;

    // État d'un canal.
    struct SvfState
    {
        double ic1 = 0.0;
        double ic2 = 0.0;

        // Avance d'un échantillon ; rend v1 (passe-bande) et v2 (passe-bas).
        void tick (const SvfCoefficients& c, double v0, double& v1, double& v2) noexcept
        {
            const double v3 = v0 - ic2;
            v1 = c.a1 * ic1 + c.a2 * v3;
            v2 = ic2 + c.a2 * ic1 + c.a3 * v3;
            ic1 = flush (2.0 * v1 - ic1);
            ic2 = flush (2.0 * v2 - ic2);
        }

        // Sortie mélangée par m0, m1, m2.
        double process (const SvfCoefficients& c, double v0) noexcept
        {
            double v1 = 0.0, v2 = 0.0;
            tick (c, v0, v1, v2);
            return c.m0 * v0 + c.m1 * v1 + c.m2 * v2;
        }

        void reset() noexcept { ic1 = ic2 = 0.0; }

        // Traîne sur une entrée nulle : l'état tombe à zéro au lieu de finir en nombres dénormaux
        // (lents), à l'échantillon près (pas de dépendance à la taille des blocs).
        static double flush (double x) noexcept { return x > -1.0e-25 && x < 1.0e-25 ? 0.0 : x; }
    };
}
