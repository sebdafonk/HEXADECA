#pragma once

#include "FxMath.h"
#include "FxSettings.h"

#include <array>

namespace decatrack::fx
{
    // Effets à traîne (module 2.6). Interface commune à tous les effets d'un slot (voir FxSlot) :
    //   prepare (fs)            alloue les lignes de retard (hors thread audio) ;
    //   reset()                 état à zéro (lignes vidées) ;
    //   setKnobs (knobs, ctx)   réglages A..F (0..1, lissés par le slot) -> coefficients ;
    //   process (l, r)          un échantillon stéréo, sur place ;
    //   tailSamples()           durée après laquelle une sortie sous le seuil de silence, sur une
    //                           entrée nulle, garantit un état négligeable.
    // Thread audio : tout sauf prepare est noexcept, sans allocation.

    // Delay stéréo : temps libre ou synchronisé sur le tempo (divisions de la noire, voir
    // knobs::delayDivision), réinjection filtrée par un passe-bas (TONE), ping-pong progressif
    // (PING : 0 = deux échos indépendants, 1 = entrée à gauche et échos croisés). Le temps suit un
    // lissage de 50 ms (glissement « bande »), sauf au premier réglage après reset.
    //
    // Freeze : la ligne est figée et sa dernière période est rejouée en boucle à la place du son sec
    // et des échos, quel que soit MIX. La période est la durée TIME, ou une longueur imposée ; en
    // changer ne perd rien. Bords de la boucle et passages adoucis en 2 ms au plus.
    class DelayFx
    {
    public:
        void prepare (double sampleRate);
        void reset() noexcept;
        void setKnobs (const FxKnobValues& knobs, const FxContext& context) noexcept;
        // loopQuarters : longueur de la boucle en noires, 0 : celle du delay. Gardé à travers reset().
        void setFreeze (bool active, double loopQuarters = 0.0) noexcept
        {
            frozen = active;
            loopLength = loopQuarters;
        }
        void setSend (double level) noexcept { send = level; }
        void process (double& left, double& right) noexcept;
        int tailSamples() const noexcept { return lineL.maxDelay(); }

        // Retard visé, en échantillons (borné à la ligne).
        double targetDelay() const noexcept { return target; }

    private:
        DelayLine lineL, lineR;
        OnePole toneL, toneR;
        double time = 2.0, target = 2.0, timeCoefficient = 1.0;
        double feedback = 0.0, ping = 0.0, mix = 0.0, toneCoefficient = 1.0, send = 1.0;
        bool fresh = true;
        bool frozen = false;
        double loopLength = 0.0, quarterSamples = 24000.0;
        double hold = 0.0, holdStep = 1.0; // part de la boucle gelée dans la sortie
        int phase = 0, seamFrames = 1;     // position dans la boucle, fondu à ses bords
    };

    // Reverb : réseau de retards à réinjection (FDN) de kReverbLines lignes, matrice de Hadamard,
    // passe-bas dans chaque boucle (DAMP), gain de chaque ligne réglé pour le temps de décroissance
    // à -60 dB (DCAY) ; avant le réseau : prédélai (PRE), passe-haut (LOWC) et deux passe-tout de
    // diffusion. Sortie stéréo (lignes paires à gauche, impaires à droite), largeur réglable (WDTH).
    class ReverbFx
    {
    public:
        static constexpr int kReverbLines = 8;

        void prepare (double sampleRate);
        void reset() noexcept;
        void setKnobs (const FxKnobValues& knobs, const FxContext& context) noexcept;
        void setSend (double level) noexcept { send = level; } // entrée du réseau, 0..1
        void process (double& left, double& right) noexcept;
        int tailSamples() const noexcept { return tail; }

    private:
        double diffuse (DelayLine& line, int length, double x) noexcept;

        std::array<DelayLine, kReverbLines> lines;
        std::array<int, kReverbLines> lengths {};
        std::array<double, kReverbLines> gains {};
        std::array<OnePole, kReverbLines> damping {};
        DelayLine preDelay, diffuser1, diffuser2;
        int diffuserLength1 = 1, diffuserLength2 = 1;
        OnePole lowCut;
        double sampleRate = 48000.0;
        double preSamples = 2.0, dampCoefficient = 1.0, lowCutCoefficient = 0.0, width = 1.0, mix = 0.0, send = 1.0;
        int tail = 1;
    };
}
