#pragma once

#include <algorithm>

namespace decatrack::mix
{
    // Gain lissé par une rampe linéaire de longueur fixe (thread audio, sans allocation).
    //
    // La valeur de l'échantillon k de la rampe vaut start + k (target - start) / length, calculée à
    // partir de k (pas par accumulation) : avancer de n échantillons d'un coup (skip) ou un par un
    // (next) donne exactement les mêmes valeurs, donc un rendu indépendant de la taille de bloc.
    // Après length échantillons, la valeur est target exactement. Un nouveau setTarget pendant une
    // rampe repart de la valeur courante : jamais de saut.
    class GainRamp
    {
    public:
        // Saute directement à value (sans rampe).
        void reset (float value) noexcept
        {
            start = value;
            target = value;
            increment = 0.0;
            position = 0;
            length = 0;
        }

        void setTarget (float newTarget, int rampSamples) noexcept
        {
            if (newTarget == target)
                return;

            start = current();
            target = newTarget;
            position = 0;
            length = std::max (rampSamples, 0);
            increment = length > 0 ? (static_cast<double> (target) - start) / static_cast<double> (length) : 0.0;
        }

        // Valeur pour le prochain échantillon.
        float current() const noexcept
        {
            return position >= length ? target : static_cast<float> (start + increment * static_cast<double> (position));
        }

        float getTarget() const noexcept { return target; }
        bool isRamping() const noexcept { return position < length; }

        float next() noexcept
        {
            const float value = current();

            if (position < length)
                ++position;

            return value;
        }

        void skip (int numSamples) noexcept
        {
            if (numSamples > 0)
                position = std::min (length, position + numSamples);
        }

    private:
        double start = 1.0;
        double increment = 0.0;
        float target = 1.0f;
        int position = 0;
        int length = 0;
    };
}
