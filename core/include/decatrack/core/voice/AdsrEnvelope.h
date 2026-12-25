#pragma once

#include <cstdint>

namespace decatrack::voice
{
    // Enveloppe de volume ADSR, calculée à l'échantillon (thread audio : noexcept, sans allocation).
    //
    //   Attack  : rampe linéaire de 0 à 1 (attaque nulle : la note démarre à 1, transitoire intact) ;
    //   Decay   : courbe exponentielle de 1 vers Sustain ;
    //   Sustain : palier jusqu'à noteOff() ;
    //   Release : courbe exponentielle du niveau courant vers 0, puis fin.
    //
    // Les courbes exponentielles visent un peu au-delà de leur cible (de kCurve fois l'écart) :
    // elles l'atteignent donc exactement à la fin du temps réglé, sans traîne infinie. noteOff()
    // part du niveau courant, quel que soit l'étage : aucun saut, donc aucun clic. Decay (si
    // Sustain < 1) et Release durent au moins le fondu anti-clic.
    class AdsrEnvelope
    {
    public:
        enum class Stage
        {
            Idle,
            Attack,
            Decay,
            Sustain,
            Release,
        };

        // Écart visé au-delà de la cible, relatif (0.01 : la courbe tombe à -40 dB de l'écart).
        static constexpr double kCurve = 0.01;

        struct Settings
        {
            std::int64_t attackSamples = 0;
            std::int64_t decaySamples = 0;
            double sustain = 1.0; // 0..1
            std::int64_t releaseSamples = 0;
        };

        // Règle les durées (échantillons), bornées par minSamples pour Decay et Release.
        void start (const Settings& settings, std::int64_t minSamples) noexcept;
        void noteOff() noexcept;
        void reset() noexcept;

        // Niveau de l'échantillon courant, puis avance d'un échantillon.
        double next() noexcept
        {
            const double value = level;
            advance();
            return value;
        }

        Stage stage() const noexcept { return current; }
        bool isActive() const noexcept { return current != Stage::Idle; }
        double currentLevel() const noexcept { return level; }

    private:
        void advance() noexcept;
        void beginCurve (Stage stage, double from, double to, std::int64_t samples) noexcept;
        void enterDecayOrSustain() noexcept;

        Settings settings;
        Stage current = Stage::Idle;
        double level = 0.0;
        std::int64_t counter = 0;   // échantillons restants (Decay, Release) ou écoulés (Attack)
        double coefficient = 0.0;   // courbe : level = target + (level - target) * coefficient
        double curveTarget = 0.0;
        double endValue = 0.0;
    };
}
