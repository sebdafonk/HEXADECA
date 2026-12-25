#pragma once

#include "FxSettings.h"
#include "FxSlot.h"
#include "TrackEq.h"
#include "TrackFilter.h"

namespace decatrack::fx
{
    // Traitement d'une piste après sa voix (module 2.4) : filtre multimode avec son enveloppe, puis
    // EQ trois bandes, puis (module 2.6) les kNumFxSlots slots d'effet en série (FxSlot). Réglages par note : appliqués à chaque trig Sample (enveloppe relancée), et
    // changés par les p-locks d'un trig Lock (enveloppe non relancée). Entre deux notes, les
    // réglages restent ceux de la dernière.
    //
    // Aux réglages par défaut (filtre Off, EQ à 0 dB, slots Off), rien n'est calculé : le signal passe bit à
    // bit. Sinon (isBypassed() faux), le moteur passe la piste par process() même sans note, sur
    // une entrée nulle : la traîne du filtre (résonance) n'est pas coupée, et le rendu ne dépend pas
    // de l'instant où la voix s'est tue (taille des blocs).
    //
    // Thread audio : tout sauf prepare (qui alloue les lignes de retard) est noexcept, sans
    // allocation, sans verrou.
    class TrackFx
    {
    public:
        void prepare (double sampleRate)
        {
            filter.prepare (sampleRate);
            highCut.prepare (sampleRate);
            eq.prepare (sampleRate);

            for (auto& slot : slots)
                slot.prepare (sampleRate);
        }

        void reset() noexcept
        {
            filter.reset();
            highCut.reset();
            eq.reset();

            for (auto& slot : slots)
                slot.reset();

            locked = held = false;
            applyFreeze();
        }

        void set (const TrackFxParams& params, bool startEnvelope) noexcept
        {
            filter.set (params.filter, startEnvelope);
            highCutHz = params.highCutHz;
            highCut.set (highCutSettings (params), false);
            eq.set (params.eq);
            delaySend = params.delaySend;
            reverbSend = params.reverbSend;

            for (int s = 0; s < kNumFxSlots; ++s)
            {
                const auto& slotSettings = params.slots[static_cast<std::size_t> (s)];
                slots[static_cast<std::size_t> (s)].set (slotSettings, slotSettings.type == FxType::Reverb ? reverbSend : delaySend);
            }

            locked = params.freeze;
            applyFreeze();
        }

        // Freeze des delays : tenu par la touche FREEZE, ou voulu par la note (p-lock, scène).
        // loopQuarters : longueur imposée par la touche (noires), 0 : celle du delay.
        void holdFreeze (bool active, double loopQuarters = 0.0) noexcept
        {
            held = active;
            heldLoop = loopQuarters;
            applyFreeze();
        }
        void lockFreeze (bool active) noexcept { locked = active; applyFreeze(); }
        void releaseFreeze() noexcept { lockFreeze (false); } // arrêt du transport
        bool isFrozen() const noexcept { return held || locked; }

        // Durée d'une noire en échantillons (delay synchronisé), à chaque bloc.
        void setTempo (double samplesPerQuarter) noexcept
        {
            for (auto& slot : slots)
                slot.setTempo (samplesPerQuarter);
        }

        // Modulation des LFO (module 2.5) : filtre en rampe linéaire de rampSamples échantillons,
        // gains d'EQ par paliers (coefficients recalculés à chaque appel). Les réglages de params()
        // restent ceux de la note, sans la modulation.
        void setModulation (const FxModulation& modulation, int rampSamples) noexcept
        {
            filter.setModulation (modulation.cutoffOctaves, modulation.resonance, modulation.envDepth, rampSamples);
            eq.setGainOffsets (modulation.eqGainDb);

            for (int s = 0; s < kNumFxSlots; ++s)
                slots[static_cast<std::size_t> (s)].setModulation (modulation.slotKnobs[static_cast<std::size_t> (s)], rampSamples);
        }

        // Traite left / right sur place.
        void process (float* left, float* right, int numSamples) noexcept
        {
            filter.process (left, right, numSamples);
            highCut.process (left, right, numSamples);
            eq.process (left, right, numSamples);

            for (auto& slot : slots)
                slot.process (left, right, numSamples);
        }

        // Seulement si isBypassed() : avance rampes et enveloppe sans toucher au signal.
        void skip (int numSamples) noexcept { process (nullptr, nullptr, numSamples); }

        TrackFxParams params() const noexcept
        {
            return { filter.settings(), eq.settings(), { slots[0].settings(), slots[1].settings() }, locked,
                     delaySend, reverbSend, highCutHz };
        }

        bool isBypassed() const noexcept
        {
            return filter.isBypassed() && highCut.isBypassed() && eq.isBypassed() && slots[0].isBypassed()
                   && slots[1].isBypassed();
        }

        const TrackFilter& getFilter() const noexcept { return filter; }
        const TrackEq& getEq() const noexcept { return eq; }
        const FxSlot& slot (int index) const noexcept { return slots[static_cast<std::size_t> (index)]; }

    private:
        static_assert (kNumFxSlots == 2);

        // Passe-bas sans enveloppe ni bosse propre : la résonance du filtre principal, au plus.
        static FilterSettings highCutSettings (const TrackFxParams& params) noexcept
        {
            FilterSettings settings;
            settings.type = params.highCutHz < 20000.0 ? FilterType::LowPass : FilterType::Off;
            settings.cutoffHz = params.highCutHz;
            settings.resonance = params.filter.resonance;
            return settings;
        }

        void applyFreeze() noexcept
        {
            for (auto& slot : slots)
                slot.setFreeze (held || locked, held ? heldLoop : 0.0);
        }

        bool held = false, locked = false;
        double heldLoop = 0.0;

        TrackFilter filter, highCut;
        TrackEq eq;
        double delaySend = 1.0, reverbSend = 1.0, highCutHz = 20000.0;
        std::array<FxSlot, kNumFxSlots> slots {};
    };
}
