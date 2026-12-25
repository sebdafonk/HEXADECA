#pragma once

#include "FxMath.h"
#include "FxSettings.h"

namespace decatrack::fx
{
    // Effets de couleur et de dynamique (module 2.6), même interface que ceux de TimeFx.h.

    // Compresseur stéréo lié : détecteur de crête (max des deux canaux) à attaque et relâchement
    // exponentiels (ATK, REL) ; au-dessus du seuil (THR), gain = (niveau / seuil)^(1 / RAT - 1) ;
    // gain de compensation (GAIN) ; MIX 0.5 : compression parallèle.
    class CompFx
    {
    public:
        void prepare (double sampleRate);
        void reset() noexcept { envelope = 0.0; }
        void setKnobs (const FxKnobValues& knobs, const FxContext& context) noexcept;
        void process (double& left, double& right) noexcept;
        int tailSamples() const noexcept { return tail; }

        double gainReduction() const noexcept { return lastGain; } // dernier gain appliqué (<= 1)

    private:
        double envelope = 0.0, lastGain = 1.0;
        double threshold = 1.0, exponent = 0.0, attack = 1.0, release = 1.0, makeup = 1.0, mix = 1.0;
        int tail = 1;
    };

    // Lo-fi : saturation douce (DRIV, mêlée progressivement au signal), réduction de la résolution
    // (BITS : 24 .. 2 bits), échantillonnage-blocage à une fréquence réduite (SRAT : fs .. fs / 128),
    // puis passe-bas (TONE).
    class LofiFx
    {
    public:
        void prepare (double sampleRate);
        void reset() noexcept;
        void setKnobs (const FxKnobValues& knobs, const FxContext& context) noexcept;
        void process (double& left, double& right) noexcept;
        int tailSamples() const noexcept { return tail; }

    private:
        double crush (double x) const noexcept;

        OnePole toneL, toneR;
        double heldL = 0.0, heldR = 0.0, holdPhase = 1.0;
        double drive = 1.0, driveAmount = 0.0, steps = 8388608.0, rate = 1.0, toneCoefficient = 1.0, mix = 1.0;
        int tail = 1;
    };

    // Spatializer : retard de Haas sur un canal (HAAS, -30..+30 ms, l'autre canal retardé du
    // minimum de la ligne, 2 échantillons), largeur stéréo mid/side (WDTH : gain du côté 0..2),
    // graves en mono sous MONO (passe-haut du côté), gain de sortie (GAIN, -12..+12 dB).
    class SpatialFx
    {
    public:
        void prepare (double sampleRate);
        void reset() noexcept;
        void setKnobs (const FxKnobValues& knobs, const FxContext& context) noexcept;
        void process (double& left, double& right) noexcept;
        int tailSamples() const noexcept { return lineL.maxDelay(); }

    private:
        DelayLine lineL, lineR;
        OnePole sideLow;
        double delayL = 2.0, delayR = 2.0, width = 1.0, monoCoefficient = 0.0, gain = 1.0;
        bool mono = false;
    };
}
