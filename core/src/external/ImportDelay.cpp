#include "ImportContext.h"

#include <algorithm>
#include <cmath>

// Delay de la machine (TIME, FB, VOL, BASE, WDTH, SEND) : le son sec passe au niveau DIR, les échos
// s'y ajoutent au niveau VOL, et SEND dose ce qui entre dans la ligne (DelaySend). En répéteur
// (LOCK, « freeze »), aucun écho ne s'entend tant que SEND n'est pas ramené à 0 : dosage à 0,
// réinjection à 0 pour que la touche FREEZE boucle le son tel quel.
namespace decatrack::external
{
    namespace
    {
        constexpr int kDelayPing = 0, kDelayDir = 2, kDelaySync = 3, kDelayLock = 4; // page SETUP : X, TAPE, DIR, SYNC, LOCK, PASS
        constexpr int kTimeKnob = 0, kFeedbackKnob = 1, kToneKnob = 2, kPingKnob = 4, kMixKnob = 5;
    }

    // TIME de la machine : (valeur + 1) / 64 noire. Division DecaTrack la plus proche.
    float delayTimeKnob (std::uint8_t value) noexcept
    {
        const double quarters = (value + 1) / 64.0;
        int best = 0;

        for (int d = 1; d < fx::knobs::kNumDelayDivisions; ++d)
            if (std::abs (fx::knobs::delayDivisionQuarters (d) - quarters)
                < std::abs (fx::knobs::delayDivisionQuarters (best) - quarters))
                best = d;

        return (static_cast<float> (best) + 0.5f) / static_cast<float> (fx::knobs::kNumDelayDivisions);
    }

    // Dosage DecaTrack : sec entier jusqu'à 0,5, échos entiers au-delà. Le rapport VOL / DIR est gardé.
    float delayMixKnob (std::uint8_t volume, std::uint8_t dir) noexcept
    {
        const double echoes = volume / 127.0, dry = dir / 127.0;
        const double mix = echoes <= 0.0 ? 0.0 : echoes <= dry ? 0.5 * echoes / dry : 1.0 - 0.5 * dry / echoes;
        return static_cast<float> (mix);
    }

    void importDelay (ImportContext& context, model::TrackSound& sound, int slot, const std::uint8_t* values,
                      const std::uint8_t* setup, bool used, bool sent, DelayInfo& delay)
    {
        const bool repeater = setup[kDelayLock] != 0;
        const bool sync = setup[kDelaySync] != 0;
        const std::uint8_t volume = values[2], send = values[5];
        delay.present |= 1u << slot;

        if (! repeater && (volume == 0 || (send == 0 && ! sent)))
            return; // aucun écho ne s'entend sur la machine

        setFx (sound, slot, fx::FxType::Delay);
        const auto set = [&] (int knob, float value) { sound.setParam (model::fxKnobParam (slot, knob), value); };

        if (sync)
            set (kTimeKnob, delayTimeKnob (values[0]));

        if (repeater)
        {
            set (kMixKnob, 0.0f);
            set (kFeedbackKnob, 0.0f);
            set (kToneKnob, 1.0f);
            context.report.ignore ("delay used as repeater: mix at 0, freeze it with FREEZE", used ? 1 : 0);
            return;
        }

        delay.imported |= 1u << slot;
        delay.sync = sync;
        delay.dir = setup[kDelayDir];
        set (kMixKnob, delayMixKnob (volume, delay.dir));
        set (kFeedbackKnob, static_cast<float> (values[1]) / 127.0f);
        sound.setParam (model::ParamId::DelaySend, static_cast<float> (send) / 127.0f);

        // X : ping-pong. BASE et WDTH (filtres de la boucle) : TONE suit la coupure haute (BASE + WDTH),
        // le passe-haut BASE n'a pas d'équivalent. Aux valeurs d'origine (BASE 0, WDTH 127), rien ne change.
        if (setup[kDelayPing] != 0)
            set (kPingKnob, 1.0f);

        if (values[3] != 0 || values[4] != 127)
            set (kToneKnob, std::min (1.0f, static_cast<float> (values[3] + values[4]) / 127.0f));

        context.report.ignore ("delay: BASE and WDTH approximated by TONE (the high-pass is not kept)",
                               used && (values[3] != 0 || values[4] != 127) ? 1 : 0);
    }
}
