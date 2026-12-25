#pragma once

#include "FxMath.h"
#include "FxSettings.h"

#include <array>

namespace decatrack::fx
{
    // Effets de modulation (module 2.6), même interface que ceux de TimeFx.h. Leur oscillateur
    // (sinus) avance d'un pas fixe par échantillon traité : le rendu ne dépend pas de la taille des
    // blocs. WDTH décale la phase du canal droit (1 = un demi-cycle).

    // Chorus et flanger : ligne de retard modulée, retard = DLY x (1 + 0.9 DEPT x sinus), lu par
    // interpolation d'Hermite, réinjection -0.95..+0.95 (FB, 0 au milieu). Ils ne diffèrent que par
    // la plage de DLY (chorus 5..30 ms, flanger 0.2..10 ms).
    class ModDelayFx
    {
    public:
        explicit ModDelayFx (bool isFlanger) noexcept : flanger (isFlanger) {}

        void prepare (double sampleRate);
        void reset() noexcept;
        void setKnobs (const FxKnobValues& knobs, const FxContext& context) noexcept;
        void process (double& left, double& right) noexcept;
        int tailSamples() const noexcept { return lineL.maxDelay(); }

    private:
        bool flanger;
        DelayLine lineL, lineR;
        double phase = 0.0, increment = 0.0, offset = 0.0;
        double base = 2.0, depth = 0.0, feedback = 0.0, mix = 0.0;
    };

    // Phaser : kPhaserStages passe-tout du premier ordre (intégrateur trapézoïdal) de même fréquence,
    // centre FREQ x 2^(3 octaves x DEPT x sinus), réinjection -0.9..+0.9 (FB). Les creux viennent du
    // mélange avec le signal sec (MIX 0.5 : les deux à plein gain).
    class PhaserFx
    {
    public:
        static constexpr int kPhaserStages = 6;

        void prepare (double sampleRate);
        void reset() noexcept;
        void setKnobs (const FxKnobValues& knobs, const FxContext& context) noexcept;
        void process (double& left, double& right) noexcept;
        int tailSamples() const noexcept { return tail; }

    private:
        struct Channel
        {
            std::array<double, kPhaserStages> states {};
            double last = 0.0;

            double process (double x, double g, double feedback) noexcept;
        };

        Channel channelL, channelR;
        double sampleRate = 48000.0;
        double phase = 0.0, increment = 0.0, offset = 0.0;
        double center = 600.0, depth = 0.0, feedback = 0.0, mix = 0.0;
        int tail = 1;
    };
}
