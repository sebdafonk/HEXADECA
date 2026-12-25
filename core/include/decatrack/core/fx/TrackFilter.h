#pragma once

#include "FxSettings.h"
#include "Svf.h"
#include "../mix/GainRamp.h"
#include "../voice/AdsrEnvelope.h"

#include <array>

namespace decatrack::fx
{
    // Filtre multimode stéréo d'une piste (module 2.4) : SVF 12 dB/octave (passe-bas, passe-bande,
    // passe-haut, coupe-bande) et son enveloppe AD, qui ajoute envDepth octaves à la coupure à son
    // sommet. Coupure effective = cutoffHz x 2^(envDepth x enveloppe), recalculée à chaque échantillon
    // tant qu'elle bouge (bornée à 10 Hz .. 0.45 fs).
    //
    // Lissage : un changement de réglage (coupure, résonance, profondeur) suit une rampe linéaire de
    // voice::kDeclickSeconds ; un changement de type fond la sortie de l'ancien type vers le nouveau
    // sur la même durée (pas de clic). Tout est compté en échantillons depuis set() : le rendu ne
    // dépend pas de la taille des blocs.
    //
    // Off sans fondu en cours : aucun calcul, le signal passe bit à bit (l'état est remis à zéro,
    // l'enveloppe continue d'avancer). Thread audio : tout sauf prepare est noexcept, sans allocation.
    class TrackFilter
    {
    public:
        void prepare (double sampleRate) noexcept;
        void reset() noexcept; // réglages par défaut, état à zéro, sans rampe

        // Nouveaux réglages, à partir du prochain échantillon. startEnvelope : relance l'enveloppe
        // (départ d'une note) ; sinon elle continue avec ses temps d'origine.
        void set (const FilterSettings& settings, bool startEnvelope) noexcept;

        // Modulation des LFO (module 2.5) : octaves ajoutées à la coupure, résonance et profondeur
        // d'enveloppe ajoutées aux réglages, chacune en rampe linéaire de rampSamples échantillons.
        void setModulation (double cutoffOctaves, double resonance, double envDepth, int rampSamples) noexcept;

        void process (float* left, float* right, int numSamples) noexcept;

        bool isBypassed() const noexcept;
        const FilterSettings& settings() const noexcept { return current; }
        double envelopeLevel() const noexcept { return envelope.currentLevel(); }

    private:
        using Weights = std::array<double, 3>; // sortie = w0 v0 + w1 k v1 + w2 v2

        static Weights typeWeights (FilterType type) noexcept;
        Weights currentWeights() const noexcept;
        void skipBypassed (int numSamples) noexcept;
        void updateCoefficients (double cutoff, double resonance, double modulation) noexcept;

        double sampleRate = 48000.0;
        int rampSamples = 96;
        std::int64_t declickSamples = 96;
        FilterSettings current;
        mix::GainRamp cutoffRamp, resonanceRamp, depthRamp, fade;
        mix::GainRamp modOctaves, modResonance, modDepth; // LFO (module 2.5)
        bool modulated = false;
        Weights fromWeights {}, toWeights {};
        voice::AdsrEnvelope envelope;
        SvfState leftState, rightState;
        SvfCoefficients coefficients;
        bool coefficientsValid = false;
        double lastCutoff = 0.0, lastResonance = 0.0, lastModulation = 0.0;
    };
}
