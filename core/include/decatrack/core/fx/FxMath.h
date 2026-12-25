#pragma once

#include "../voice/VoiceMath.h"

#include <cstdint>
#include <vector>

namespace decatrack::fx
{
    // Briques des effets de piste (module 2.6). Calculs déterministes comme les voix et le filtre
    // (voir voice/VoiceMath) : +, -, *, /, floor, sqrt, ldexp et les fonctions déterministes du
    // noyau, jamais log, exp, sin, tan ni pow de la bibliothèque C. Rendu identique en Debug et Release.

    // Contexte des réglages d'un effet : fréquence d'échantillonnage, durée d'une noire (delay
    // synchronisé), en échantillons.
    struct FxContext
    {
        double sampleRate = 48000.0;
        double samplesPerQuarter = 24000.0;
    };

    // log2 x pour x > 0 (frexp exact puis série d'atanh), erreur relative < 1e-15. x <= 0 : -1074.
    double log2Deterministic (double x) noexcept;

    // sin (2 pi p), p quelconque (seule la partie fractionnaire compte).
    double sinCycle (double p) noexcept;

    // min x 2^(k log2 (max / min)) : k = 0 -> min, k = 1 -> max (courbe exponentielle).
    double expMap (double minValue, double maxValue, double k) noexcept;

    // Saturation douce : x (27 + x^2) / (27 + 9 x^2), bornée à +-1 au-delà de |x| = 3 (pente 1 en 0).
    double softClip (double x) noexcept;

    // Mélange sec / traité : les deux à plein gain à mix = 0.5, sec seul à 0, traité seul à 1.
    inline double wetDry (double dry, double wet, double mix) noexcept
    {
        const double dryGain = mix <= 0.5 ? 1.0 : 2.0 - 2.0 * mix;
        const double wetGain = mix >= 0.5 ? 1.0 : 2.0 * mix;
        return dry * dryGain + wet * wetGain;
    }

    // Traînes : un état qui décroît tombe à zéro au lieu de finir en nombres dénormaux (lents).
    inline double flush (double x) noexcept { return x > -1.0e-20 && x < 1.0e-20 ? 0.0 : x; }

    // Coefficient d'un passe-bas à un pôle : y += a (x - y), a = 1 - e^(-2 pi f / fs).
    double onePoleCoefficient (double frequency, double sampleRate) noexcept;

    // Coefficient d'un lissage de constante de temps seconds : 1 - e^(-1 / (seconds fs)).
    double smoothingCoefficient (double seconds, double sampleRate) noexcept;

    struct OnePole
    {
        double state = 0.0;

        double lowPass (double x, double a) noexcept
        {
            state = flush (state + a * (x - state));
            return state;
        }

        void reset() noexcept { state = 0.0; }
    };

    // Ligne de retard d'un canal, de taille puissance de deux. Lecture à un retard d en échantillons
    // (d = 1 : l'échantillon écrit au dernier push), entière ou fractionnaire (Hermite 4 points).
    // prepare alloue (hors thread audio) ; le reste est noexcept, sans allocation.
    class DelayLine
    {
    public:
        void prepare (int maxDelaySamples);
        void clear() noexcept;

        void push (double x) noexcept
        {
            buffer[static_cast<std::size_t> (write)] = static_cast<float> (flush (x));
            write = (write + 1) & mask;
        }

        float at (int delay) const noexcept { return buffer[static_cast<std::size_t> ((write - delay) & mask)]; }

        // Retard borné à [2, maxDelay()].
        double read (double delay) const noexcept;

        int maxDelay() const noexcept { return size - 3; }

    private:
        std::vector<float> buffer;
        int size = 0;
        int mask = 0;
        int write = 0;
    };
}
