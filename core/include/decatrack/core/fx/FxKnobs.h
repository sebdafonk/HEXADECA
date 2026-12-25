#pragma once

#include "FxSettings.h"

namespace decatrack::fx
{
    // Réglages A..F de chaque type d'effet (module 2.6) : nom court, valeur par défaut (position
    // 0..1), et conversion position -> grandeur physique, partagée par le moteur et l'affichage.
    //
    //   DLY  : TIME, FB, TONE, SYNC, PING, MIX    REV  : DCAY, PRE, DAMP, LOWC, WDTH, MIX
    //   CHO  : DEPT, SPD, DLY, FB, WDTH, MIX      PHS  : DEPT, SPD, FREQ, FB, WDTH, MIX
    //   FLG  : DEPT, SPD, DLY, FB, WDTH, MIX      CMP  : THR, RAT, ATK, REL, GAIN, MIX
    //   LOFI : BITS, SRAT, DRIV, TONE, -, MIX     SPAT : WDTH, HAAS, MONO, GAIN, -, -
    //   DJEQ : LSF, -, HSF, LOWG, MIDG, HIG       COMB : PTCH, TUNE, LP, FB, -, MIX
    struct FxKnobInfo
    {
        const char* name; // nullptr : réglage sans effet pour ce type
        double defaultValue;
    };

    FxType fxTypeFromValue (double value) noexcept;
    const char* fxTypeName (FxType type) noexcept; // "OFF", "DLY", "REV"...
    const FxKnobInfo& fxKnobInfo (FxType type, int knob) noexcept;
    FxKnobValues fxDefaultKnobs (FxType type) noexcept;

    namespace knobs
    {
        // Delay. Synchronisé (SYNC >= 0.5) : TIME choisit une division de la noire parmi
        // kNumDelayDivisions (1/32 .. 1 mesure de 4/4) ; libre : 1 ms .. 2 s, exponentiel.
        inline constexpr int kNumDelayDivisions = 14;
        inline constexpr double kMaxDelaySeconds = 2.5; // ligne de retard (allouée au prepare)

        int delayDivision (double k) noexcept;
        double delayDivisionQuarters (int division) noexcept;
        const char* delayDivisionName (int division) noexcept; // "1/16", "1/8D", "1/4T"...
        inline bool delaySync (double k) noexcept { return k >= 0.5; }
        double delayFreeMs (double k) noexcept; // 1 ms .. 2 s
        inline double delayFeedback (double k) noexcept { return k < 0.0 ? 0.0 : (k > 0.99 ? 0.99 : k); }
        double toneHz (double k) noexcept; // 500 Hz .. 20 kHz (passe-bas)

        // Reverb.
        double reverbDecaySeconds (double k) noexcept; // 0.2 .. 20 s (RT60)
        inline double reverbPreDelayMs (double k) noexcept { return k * 250.0; }
        double reverbDampHz (double k) noexcept;   // 20 kHz (0) .. 1 kHz (1), passe-bas dans la boucle
        double reverbLowCutHz (double k) noexcept; // 20 Hz .. 1 kHz, passe-haut à l'entrée

        // Chorus, flanger, phaser.
        double modSpeedHz (double k) noexcept; // 0.02 .. 10 Hz
        double chorusDelayMs (double k) noexcept;  // 5 .. 30 ms
        double flangerDelayMs (double k) noexcept; // 0.2 .. 10 ms
        inline double modFeedback (double k) noexcept { return (2.0 * k - 1.0) * 0.95; } // -0.95 .. +0.95
        double phaserCenterHz (double k) noexcept; // 100 Hz .. 4 kHz
        inline constexpr double kPhaserOctaves = 3.0; // excursion à DEPTH = 1

        // Compresseur.
        inline double compThresholdDb (double k) noexcept { return -60.0 + 60.0 * k; }
        double compRatio (double k) noexcept;     // 1 .. 20
        double compAttackMs (double k) noexcept;  // 0.1 .. 100 ms
        double compReleaseMs (double k) noexcept; // 10 .. 2000 ms
        inline double compMakeupDb (double k) noexcept { return 24.0 * k; }

        // Lo-fi.
        int lofiBits (double k) noexcept;            // 24 (0) .. 2 (1)
        double lofiRateRatio (double k) noexcept;    // 1 (0) .. 1/128 (1) de la fréquence d'échantillonnage
        inline double lofiDriveDb (double k) noexcept { return 24.0 * k; }

        // Spatializer.
        inline double spatialWidth (double k) noexcept { return 2.0 * k; }              // gain du côté (S)
        inline double spatialHaasMs (double k) noexcept { return (2.0 * k - 1.0) * 30.0; } // < 0 : gauche retardée
        double spatialMonoHz (double k) noexcept;                                         // 0 (off) ou 20 .. 500 Hz
        inline double spatialGainDb (double k) noexcept { return (2.0 * k - 1.0) * 12.0; }

        // EQ DJ : coupures des deux croisements, gain linéaire d'une bande (0 : coupée, 0.5 : 0 dB
        // exactement, 1 : +12 dB).
        double djLowHz (double k) noexcept;  // 40 .. 1000 Hz (200 Hz au milieu)
        double djHighHz (double k) noexcept; // 1 .. 16 kHz (4 kHz au milieu)
        double djGain (double k) noexcept;

        // Comb : PTCH par demi-tons sur 8 octaves à partir du Do 1 (note MIDI 24), TUNE +-2 demi-tons.
        int combNote (double pitch) noexcept;
        double combHz (double pitch, double tune) noexcept;
        inline double combFeedback (double k) noexcept { return 0.98 * k; }
    }
}
