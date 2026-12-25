#pragma once

#include "FxMath.h"
#include "FxSettings.h"
#include "Svf.h"

namespace decatrack::fx
{
    // Effets de timbre (module 2c), même interface que ceux de ModFx.h. Calculs déterministes, rendu
    // indépendant de la taille des blocs.

    // EQ « DJ » à trois bandes dont chaque gain va de la coupure complète à +12 dB. Deux croisements
    // Linkwitz-Riley à 24 dB par octave (LSF puis HSF) ; la bande grave traverse le passe-tout du
    // second croisement, si bien que la somme des trois bandes à 0 dB a un module plat (seule la
    // phase bouge).
    class DjEqFx
    {
    public:
        void prepare (double sampleRate);
        void reset() noexcept;
        void setKnobs (const FxKnobValues& knobs, const FxContext& context) noexcept;
        void process (double& left, double& right) noexcept;
        int tailSamples() const noexcept { return tail; }

    private:
        struct Channel
        {
            // Premier croisement : split donne grave et reste, low et high doublent la pente ; align
            // est le passe-tout du second croisement, appliqué au grave.
            SvfState split, low, high, align;
            SvfState split2, mid, top;
        };

        double processChannel (Channel& channel, double x) const noexcept;

        Channel channelL, channelR;
        SvfCoefficients first, second;
        double lowGain = 1.0, midGain = 1.0, highGain = 1.0;
        int tail = 1;
    };

    // Comb accordé : y = x + FB x passe-bas (y retardé d'une période de la note PTCH + TUNE). La
    // sortie est multipliée par sqrt (1 - FB^2) : le niveau moyen ne monte pas avec FB.
    class CombFx
    {
    public:
        void prepare (double sampleRate);
        void reset() noexcept;
        void setKnobs (const FxKnobValues& knobs, const FxContext& context) noexcept;
        void process (double& left, double& right) noexcept;
        int tailSamples() const noexcept { return lineL.maxDelay(); }

    private:
        double processChannel (DelayLine& line, OnePole& filter, double x) const noexcept;

        DelayLine lineL, lineR;
        OnePole filterL, filterR;
        double delay = 2.0, damping = 1.0, feedback = 0.0, scale = 1.0, mix = 1.0;
    };
}
