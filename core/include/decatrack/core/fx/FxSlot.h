#pragma once

#include "ColorFx.h"
#include "FxSettings.h"
#include "ModFx.h"
#include "TimeFx.h"
#include "ToneFx.h"
#include "../mix/GainRamp.h"

#include <array>

namespace decatrack::fx
{
    // Un slot d'effet d'une piste (module 2.6) : un type (FxType) et ses réglages A..F. Tous les
    // effets sont alloués au prepare (lignes de retard comprises) ; seul celui du type choisi tourne.
    //
    // Lissage : chaque réglage suit une rampe linéaire de voice::kDeclickSeconds (2 ms), modulation
    // des LFO comprise (rampe donnée par le moteur) ; les coefficients de l'effet sont recalculés à
    // chaque échantillon où un réglage a bougé. Changement de type : l'ancien effet (réglages figés)
    // fond vers le nouveau, parti d'un état vide, sur 2 ms : pas de clic. Tout est compté à
    // l'échantillon : le rendu ne dépend pas de la taille des blocs.
    //
    // Off sans fondu : aucun calcul, le signal passe bit à bit. Sinon le moteur passe la piste par
    // le slot même sans note (traînes). Veille : quand l'entrée est nulle et la sortie sous
    // kSilenceThreshold depuis la traîne de l'effet (tailSamples + 50 ms), l'état est remis à zéro
    // et plus rien n'est calculé jusqu'au prochain échantillon non nul en entrée (décision prise à
    // l'échantillon : elle aussi indépendante de la taille des blocs).
    //
    // Thread audio : tout sauf prepare est noexcept, sans allocation, sans verrou.
    class FxSlot
    {
    public:
        static constexpr double kSilenceThreshold = 1.0e-5; // -100 dB

        void prepare (double sampleRate);
        void reset() noexcept; // Off, réglages par défaut, états à zéro, sans rampe

        // Nouveaux réglages, à partir du prochain échantillon (même type : rampes ; autre type : fondu).
        // send : entrée du delay ou de la reverb (0..1), sans effet sur les autres types.
        void set (const FxSlotSettings& settings, double send = 1.0) noexcept;

        // Gèle le delay du slot (sans effet sur les autres types).
        void setFreeze (bool active, double loopQuarters = 0.0) noexcept { delay.setFreeze (active, loopQuarters); }

        // Durée d'une noire en échantillons (delay synchronisé) ; recalcul au prochain échantillon.
        void setTempo (double samplesPerQuarter) noexcept;

        // Décalage de chaque réglage par les LFO (module 2.5), en rampe de rampSamples échantillons.
        void setModulation (const FxKnobValues& offsets, int rampSamples) noexcept;

        void process (float* left, float* right, int numSamples) noexcept;

        bool isBypassed() const noexcept { return current.type == FxType::Off && ! fade.isRamping(); }
        bool isSleeping() const noexcept { return sleeping; }
        const FxSlotSettings& settings() const noexcept { return current; }

        // Valeur lissée (modulation comprise) appliquée au dernier échantillon traité.
        const FxKnobValues& appliedKnobs() const noexcept { return applied; }

        const DelayFx& getDelay() const noexcept { return delay; }
        const CompFx& getComp() const noexcept { return comp; }

    private:
        void processType (FxType type, double& left, double& right) noexcept;
        void resetType (FxType type) noexcept;
        void updateKnobs() noexcept;
        void skip (int numSamples) noexcept;
        int tailOf (FxType type) const noexcept;

        FxContext context;
        int rampSamples = 96;
        FxSlotSettings current;
        FxType previous = FxType::Off;
        mix::GainRamp fade, sendRamp;
        std::array<mix::GainRamp, kFxKnobs> knobRamps {};
        std::array<mix::GainRamp, kFxKnobs> modRamps {};
        bool modulated = false;
        FxKnobValues applied {};
        bool dirty = true;
        int sleepWindow = 1;
        int quiet = 0;
        bool sleeping = false;

        DelayFx delay;
        ReverbFx reverb;
        ModDelayFx chorus { false };
        PhaserFx phaser;
        ModDelayFx flanger { true };
        CompFx comp;
        LofiFx lofi;
        SpatialFx spatial;
        DjEqFx djEq;
        CombFx comb;
    };
}
