#pragma once

#include "Params.h"
#include "TrigCondition.h"
#include "../Constants.h"

#include <array>
#include <cstdint>
#include <vector>

namespace decatrack::model
{
    enum class TrigType : std::uint8_t
    {
        None = 0,
        Sample = 1, // déclenche le sample
        Lock = 2,   // n'applique que les p-locks, sans redéclencher (trig « sans note »)
        // Trigless trig (2d) : comme Lock, sans rejouer le sample, mais relance les LFO et l'enveloppe du filtre.
        Trigless = 3,
    };

    inline constexpr int kNumTrigTypes = 4;

    inline constexpr int kFollowPatternLength = 0;
    inline constexpr int kFollowPatternScale = -1; // vitesse d'une piste : celle du pattern
    // Longueur maîtresse infinie (2026-12-19) : le pattern ne passe au suivant que sur « chaînage après N pas ».
    inline constexpr int kInfiniteSteps = 4096;
    inline constexpr int kMaxChainAfter = 1024;

    // Vitesse du pattern : multiplicateur de la double-croche (échelle 1 = un pas par double-croche).
    // Valeurs écrites dans les fichiers : ne pas renuméroter.
    enum class PatternScale : std::uint8_t
    {
        OneEighth = 0,     // x1/8 : un pas = 2 noires
        OneQuarter = 1,    // x1/4 : un pas = 1 noire
        Half = 2,          // x1/2 : un pas = 1 croche
        ThreeQuarters = 3, // x3/4 : un pas = 1/3 de noire (croches de triolet)
        One = 4,           // x1   : un pas = 1 double-croche
        ThreeHalves = 5,   // x3/2 : un pas = 1/6 de noire (doubles-croches de triolet)
        Two = 6,           // x2   : un pas = 1 triple-croche
    };

    inline constexpr int kNumPatternScales = 7;

    // Durée d'un pas à l'échelle 1, en noires.
    inline constexpr double kBaseStepPpq = 0.25;

    constexpr double scaleFactor (PatternScale scale) noexcept
    {
        switch (scale)
        {
            case PatternScale::OneEighth:     return 0.125;
            case PatternScale::OneQuarter:    return 0.25;
            case PatternScale::Half:          return 0.5;
            case PatternScale::ThreeQuarters: return 0.75;
            case PatternScale::ThreeHalves:   return 1.5;
            case PatternScale::Two:           return 2.0;
            case PatternScale::One:           break;
        }

        return 1.0;
    }

    // Swing en % : 50 = aucun ; à S %, chaque pas impair de la grille (2e, 4e... double-croche) tombe
    // à S % de la paire de pas, soit un retard de (2 S / 100 - 1) pas.
    inline constexpr int kMinSwing = 50;
    inline constexpr int kMaxSwing = 75;
    inline constexpr int kFollowPatternSwing = 0; // swing d'une piste : celui du pattern

    // Valeur de paramètre propre à un pas.
    struct ParamLock
    {
        ParamId param = ParamId::Pitch;
        float value = 0.0f;

        bool operator== (const ParamLock&) const = default;
    };

    struct Step
    {
        TrigType trig = TrigType::None;

        // Au plus un lock par paramètre, triés par ParamId. Passer par setLock / removeLock.
        std::vector<ParamLock> locks;

        // Condition du trig (module 2.2) : le trig ne joue que si elle est vraie.
        TrigCondition condition {};

        // Micro-timing (module 2.2) : décalage du trig en 1/kMicroTimingDivisions de pas,
        // kMinMicroTiming..kMaxMicroTiming (négatif : en avance). Passer par setMicroTiming.
        int microTiming = 0;

        // Trig d'enregistrement (module 2.9) : relance le recorder de la piste. Indépendant du trig
        // Sample ou Lock ; il partage condition et micro-timing, et passe avant eux au même instant.
        bool record = false;

        // Slide (2026-12-17) : les valeurs verrouillées sur ce pas ou sur le trig suivant de la piste
        // glissent de l'une à l'autre jusqu'à ce trig. Sans effet sur un pas sans trig.
        bool slide = false;

        // One-shot (2d) : le trig Sample (oneShot) ou d'enregistrement (recordOneShot) ne part qu'une fois,
        // puis tous les one-shots de même sorte de la piste attendent d'être réarmés (seq::Sequencer).
        bool oneShot = false;
        bool recordOneShot = false;

        bool isOneShot() const noexcept { return oneShot && trig == TrigType::Sample; }
        bool isRecordOneShot() const noexcept { return recordOneShot && record; }

        bool hasTrig() const noexcept { return trig != TrigType::None; }
        bool isActive() const noexcept { return hasTrig() || record; } // quelque chose à jouer

        void setMicroTiming (int value) noexcept
        {
            microTiming = value < kMinMicroTiming ? kMinMicroTiming : (value > kMaxMicroTiming ? kMaxMicroTiming : value);
        }

        // Valeur bornée par clampParam. Remplace un lock existant sur le même paramètre.
        void setLock (ParamId param, float value);
        bool removeLock (ParamId param);
        const ParamLock* findLock (ParamId param) const noexcept;

        bool isDefault() const noexcept
        {
            return trig == TrigType::None && locks.empty() && condition.isNone() && microTiming == 0 && ! record && ! slide
                   && ! oneShot && ! recordOneShot;
        }

        bool operator== (const Step&) const = default;
    };

    // Les pas d'une piste dans un pattern.
    struct TrackPattern
    {
        std::array<Step, kMaxSteps> steps {};

        // Longueur propre de la piste (polymétrie), 1..kMaxSteps ; 0 : suit Pattern::length.
        int length = kFollowPatternLength;

        // Swing propre de la piste, kMinSwing (aucun)..kMaxSwing ; 0 : suit Pattern::swing.
        int swing = kFollowPatternSwing;

        // Vitesse propre de la piste : un PatternScale, kFollowPatternScale (-1) : celle du pattern.
        int scale = kFollowPatternScale;

        bool operator== (const TrackPattern&) const = default;
    };

    struct Pattern
    {
        std::array<TrackPattern, kNumTracks> tracks {};

        int length = kDefaultPatternLength; // 1..kMaxSteps
        int partIndex = 0;                  // part de la bank utilisée par ce pattern, 0..kPartsPerBank-1
        PatternScale scale = PatternScale::One;
        int swing = kMinSwing;              // kMinSwing..kMaxSwing
        double tempo = 0.0;                 // tempo propre (Project::patternTempo) ; 0 : celui du projet

        // Durée du pattern avant de passer au suivant : sa longueur ; infinie (infinite) ; ou chainAfter pas
        // (0 : pas de réglage). Le chaînage au-delà de la longueur compte comme la longueur, sauf infinie.
        bool infinite = false;
        int chainAfter = 0;

        Step& step (int track, int stepIndex) { return tracks[static_cast<std::size_t> (track)].steps[static_cast<std::size_t> (stepIndex)]; }
        const Step& step (int track, int stepIndex) const { return tracks[static_cast<std::size_t> (track)].steps[static_cast<std::size_t> (stepIndex)]; }

        void setLength (int newLength) noexcept;
        void setPartIndex (int newPart) noexcept;
        void setScale (PatternScale newScale) noexcept;  // valeur inconnue : échelle 1
        void setSwing (int percent) noexcept;            // borné à kMinSwing..kMaxSwing
        void setTempo (double bpm) noexcept;             // borné à kMinTempo..kMaxTempo ; <= 0 : aucun

        // Longueur d'une piste : 0..kMaxSteps (0 = suit la longueur du pattern).
        void setTrackLength (int track, int newLength) noexcept;
        int trackLength (int track) const noexcept;

        // Swing d'une piste : sous kMinSwing, elle suit celui du pattern ; au-dessus, borné à kMaxSwing.
        void setTrackSwing (int track, int percent) noexcept;
        int trackSwing (int track) const noexcept;

        void setInfinite (bool on) noexcept { infinite = on; }
        void setChainAfter (int steps) noexcept;         // 0..kMaxChainAfter

        // Vitesse d'une piste : kFollowPatternScale (ou toute valeur négative) = celle du pattern, sinon un PatternScale.
        void setTrackScale (int track, int value) noexcept;
        PatternScale trackScale (int track) const noexcept;
        bool followsScale (int track) const noexcept;

        // Nombre de pas joués avant le pattern suivant.
        int playSteps() const noexcept
        {
            const int base = infinite ? kInfiniteSteps : length;
            return chainAfter > 0 && chainAfter < base ? chainAfter : base;
        }

        // Durée d'un pas en noires, d'après l'échelle.
        double stepPpq() const noexcept { return kBaseStepPpq / scaleFactor (scale); }
        double trackStepPpq (int track) const noexcept { return kBaseStepPpq / scaleFactor (trackScale (track)); }

        // Retard des pas impairs de la grille pour une piste, en noires (0 sans swing).
        double swingDelayPpq (int track) const noexcept { return (2.0 * trackSwing (track) / 100.0 - 1.0) * trackStepPpq (track); }

        bool operator== (const Pattern&) const = default;
    };
}
