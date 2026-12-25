#pragma once

#include <array>
#include <cstdint>

namespace decatrack::voice
{
    // Durée d'un grain du time-stretch (le pas entre deux grains en est la moitié).
    inline constexpr double kGrainSeconds = 0.04;
    inline constexpr double kBeatGrainSeconds = 0.016; // mode BEAT : grains courts, attaques mieux gardées

    // Alignement d'un nouveau grain : décalage cherché de -kAlignRange à +kAlignRange trames,
    // comparaison sur kAlignPoints points espacés de kAlignStride échantillons.
    inline constexpr int kAlignRange = 192;
    inline constexpr int kAlignPoints = 48;
    inline constexpr int kAlignStride = 4;

    // Time-stretch granulaire (module 2.3) : la position de la note avance à la vitesse « temps »
    // (Rate, tempo), et toutes les demi-périodes un nouveau grain part de cette position et lit le
    // sample à la vitesse « hauteur » (Pitch). Deux grains se recouvrent de moitié ; leurs fenêtres
    // f(x) = x^2 (3 - 2x) se complètent exactement (somme 1). Le premier grain de la note démarre à
    // plein gain : l'attaque du sample n'est pas adoucie. Quand les deux vitesses sont égales, les
    // deux grains lisent la même trame : le rendu est celui de la lecture directe. Sinon, la voix
    // décale le départ de chaque grain (au plus kAlignRange trames) là où il ressemble le plus à la
    // suite de l'ancien grain (corrélation normalisée, à la WSOLA) : pas de saut de phase.
    //
    // État seulement (positions virtuelles, âges, poids) ; la lecture des trames est faite par la
    // voix. Calculs : +, -, *, / seulement (déterministes). noexcept, sans allocation.
    class GrainStretch
    {
    public:
        struct Grain
        {
            bool active = false;
            bool first = false;     // premier grain de la note : montée à plein gain
            double position = 0.0;  // trame virtuelle lue
            std::int64_t age = 0;   // échantillons depuis le départ du grain
        };

        // Période d'un grain en échantillons de l'hôte (paire, au moins 4).
        void prepare (double hostRate) noexcept { setBeat (hostRate, false); }

        // Grains normaux ou courts (BEAT) ; au départ d'une note.
        void setBeat (double hostRate, bool beat) noexcept
        {
            auto period = static_cast<std::int64_t> ((beat ? kBeatGrainSeconds : kGrainSeconds) * hostRate + 0.5);
            period += period & 1;
            grainPeriod = period < 4 ? 4 : period;
        }

        void start (double pitchStepFrames) noexcept
        {
            pitchStep = pitchStepFrames;
            grains = {};
            grains[0] = { true, true, 0.0, 0 };
            newest = 0;
        }

        void setPitchStep (double frames) noexcept { pitchStep = frames; }
        double pitchIncrement() const noexcept { return pitchStep; }

        // Avant chaque échantillon : true quand le plus récent grain a fait une demi-période ; la
        // voix lance alors le suivant (launch), à la position de la note ou alignée sur l'ancien.
        bool grainDue() const noexcept { return grains[static_cast<std::size_t> (newest)].age >= grainPeriod / 2; }
        const Grain& newestGrain() const noexcept { return grains[static_cast<std::size_t> (newest)]; }

        void launch (double position) noexcept
        {
            newest = 1 - newest;
            grains[static_cast<std::size_t> (newest)] = { true, false, position, 0 };
        }

        // Poids du grain i pour l'échantillon courant (0 s'il est inactif).
        float weight (int i) const noexcept
        {
            const auto& g = grains[static_cast<std::size_t> (i)];

            if (! g.active)
                return 0.0f;

            const auto half = grainPeriod / 2;

            if (g.age < half && g.first)
                return 1.0f;

            const double x = static_cast<double> (g.age < half ? g.age : grainPeriod - g.age) / static_cast<double> (half);
            return static_cast<float> (x * x * (3.0 - 2.0 * x));
        }

        const Grain& grain (int i) const noexcept { return grains[static_cast<std::size_t> (i)]; }

        // Après chaque échantillon.
        void advance() noexcept
        {
            for (auto& g : grains)
            {
                if (! g.active)
                    continue;

                g.position += pitchStep;

                if (++g.age >= grainPeriod)
                    g.active = false;
            }
        }

        std::int64_t period() const noexcept { return grainPeriod; }

        // Trames virtuelles lues par les grains actifs : [lowest, highest] (hors interpolation).
        double lowest() const noexcept { return bound (false); }
        double highest() const noexcept { return bound (true); }

    private:
        double bound (bool high) const noexcept
        {
            bool any = false;
            double result = 0.0;

            for (const auto& g : grains)
                if (g.active && (! any || (high ? g.position > result : g.position < result)))
                {
                    result = g.position;
                    any = true;
                }

            return result;
        }

        std::array<Grain, 2> grains {};
        int newest = 0;
        std::int64_t grainPeriod = 1920;
        double pitchStep = 1.0;
    };
}
