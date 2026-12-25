#pragma once

#include "../Transport.h"

#include <cstdint>

// Métronome et pré-compte. Thread audio : aucune allocation, calculs déterministes et indépendants de
// la taille des blocs. Le clic s'ajoute au mix après le moteur : il n'est jamais enregistré.
namespace decatrack
{
    class Metronome
    {
    public:
        static constexpr int kMaxCountInBars = 2;

        void prepare (double sampleRate) noexcept;
        void setEnabled (bool shouldClick) noexcept { enabled = shouldClick; }
        void setCountInBars (int bars) noexcept;

        // Horloge interne, avant Transport::beginBlock. playRequested : lecture demandée ; bpm : tempo du
        // moment, gardé pour tout le pré-compte. Rend le nombre d'échantillons, au début d'un bloc de
        // numSamples, qui appartiennent au pré-compte (mesures de 4/4) : le transport doit rester arrêté
        // pendant eux. 0 : rien à attendre.
        int countIn (bool playRequested, double bpm, int numSamples) noexcept;

        // Après le moteur : ajoute les clics. Pendant le pré-compte, qu'il soit activé ou non.
        void render (const Transport& transport, float* left, float* right, int numSamples) noexcept;

        // Mesures restantes du pré-compte (2, 1) ; 0 : pas de pré-compte.
        int countInBarsLeft() const noexcept;

    private:
        void start (bool accent) noexcept;
        void add (float* left, float* right, int from, int to) noexcept;

        double sampleRate = 44100.0;
        bool enabled = false;
        int bars = 0;

        bool requested = false;
        std::int64_t total = 0, elapsed = 0; // pré-compte en cours si elapsed < total
        double samplesPerBeat = 22050.0;

        std::int64_t lastBeat = INT64_MIN;
        std::int64_t position = -1; // dans le clic ; -1 : silence
        double frequency = 1000.0;
        float gain = 0.0f;
    };
}
