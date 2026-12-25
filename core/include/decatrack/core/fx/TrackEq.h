#pragma once

#include "FxSettings.h"
#include "Svf.h"
#include "../mix/GainRamp.h"

#include <array>

namespace decatrack::fx
{
    // EQ stéréo d'une piste (module 2.4) : plateau grave (Q 0.707), cloche médium (Q kMidQ,
    // proportionnel au gain) et plateau aigu (Q 0.707), en série, chacun un SVF (voir Svf.h).
    //
    // Lissage : fréquence et gain de chaque bande suivent une rampe linéaire de
    // voice::kDeclickSeconds, comptée en échantillons (indépendante de la taille des blocs) ; les
    // coefficients sont recalculés à chaque échantillon pendant la rampe seulement.
    //
    // Une bande à 0 dB sans rampe en cours n'est pas calculée (et son état est remis à zéro) : son
    // gain vaut exactement 1, le signal passe donc bit à bit quand les trois bandes sont à 0 dB.
    // Thread audio : tout sauf prepare est noexcept, sans allocation.
    class TrackEq
    {
    public:
        static constexpr double kMidQ = 0.8;

        void prepare (double sampleRate) noexcept;
        void reset() noexcept; // réglages par défaut, état à zéro, sans rampe

        void set (const EqSettings& settings) noexcept; // à partir du prochain échantillon
        void process (float* left, float* right, int numSamples) noexcept;

        // Modulation des LFO (module 2.5) : dB ajoutés au gain de chaque bande (total borné à
        // +-kMaxEqGainDb), appliqués tout de suite (par paliers, sans rampe).
        void setGainOffsets (const std::array<double, kNumEqBands>& offsetsDb) noexcept;

        bool isBypassed() const noexcept;
        const EqSettings& settings() const noexcept { return current; }

    private:
        struct Band
        {
            mix::GainRamp frequency, gain;
            SvfCoefficients coefficients;
            SvfState left, right;
            bool coefficientsValid = false;

            bool isBypassed() const noexcept { return gain.getTarget() == 0.0f && ! gain.isRamping() && ! frequency.isRamping(); }
        };

        void updateCoefficients (int index, Band& band, double frequency, double gainDb) noexcept;
        float targetGain (int index, double gainDb) const noexcept;

        double sampleRate = 48000.0;
        int rampSamples = 96;
        EqSettings current;
        std::array<Band, kNumEqBands> bands {};
        std::array<double, kNumEqBands> gainOffsets {};
        bool modulated = false;
    };
}
