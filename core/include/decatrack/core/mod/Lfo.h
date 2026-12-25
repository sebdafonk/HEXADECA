#pragma once

#include "../model/Params.h"

#include <array>
#include <cstdint>

namespace decatrack::mod
{
    // LFO d'une piste (module 2.5). Les valeurs des énumérations sont celles des paramètres de la
    // part (model::ParamId::Lfo1Dest...) : ne pas renuméroter.

    // Destination. Pitch .. EqHighGain agissent en continu sur la note et le filtre/EQ de la piste ;
    // Start, Length et Rate ne comptent qu'au départ d'une note (valeur du LFO à l'instant du trig).
    enum class LfoDest
    {
        Off = 0,
        Pitch = 1,      // demi-tons
        Volume = 2,     // gain linéaire 0..1
        Pan = 3,        // -1..+1
        FilterFreq = 4, // octaves ajoutées à la coupure du filtre
        FilterReso = 5,
        FilterEnv = 6,  // octaves ajoutées à la profondeur d'enveloppe du filtre
        EqLowGain = 7,  // dB
        EqMidGain = 8,
        EqHighGain = 9,
        Start = 10,     // au départ de la note
        Length = 11,    // au départ de la note
        Rate = 12,      // octaves de vitesse, au départ de la note
        // Module 2.6 : réglages A..F du slot d'effet 1 puis 2 (0..1, en continu).
        Fx1A = 13, Fx1B = 14, Fx1C = 15, Fx1D = 16, Fx1E = 17, Fx1F = 18,
        Fx2A = 19, Fx2B = 20, Fx2C = 21, Fx2D = 22, Fx2E = 23, Fx2F = 24,
    };

    inline constexpr int kNumLfoDests = 25;

    // Machine MIDI : les destinations 1..12 sont pitch bend, aftertouch, CC1..CC10 ; 13 : vitesse des
    // notes. Profondeur 1 = +-64 (valeurs MIDI).
    inline constexpr int kMidiLfoVelocityDest = 13;
    inline constexpr double kMidiLfoSpan = 64.0;

    constexpr LfoDest fxKnobDest (int slot, int knob) noexcept
    {
        return static_cast<LfoDest> (static_cast<int> (LfoDest::Fx1A) + slot * model::kFxKnobs + knob);
    }

    static_assert (fxKnobDest (model::kNumFxSlots - 1, model::kFxKnobs - 1) == LfoDest::Fx2F);

    // Forme, phase p dans [0, 1]. Bipolaires (-1..+1) : TRI, SINE, SQR, SAW, RND, DSGN ;
    // unipolaires (0..1) : EXP, RAMP.
    enum class LfoWave
    {
        Triangle = 0, // 0, monte à +1 (p = 1/4), descend à -1 (3/4), revient à 0
        Sine = 1,     // sin 2 pi p
        Square = 2,   // +1 puis -1
        Saw = 3,      // monte de -1 à +1
        Exp = 4,      // descend de 1 à 0 en exponentielle
        Ramp = 5,     // descend de 1 à 0 en ligne droite
        Random = 6,   // une valeur au hasard par cycle (tirage déterministe, sans état)
        Design = 7,   // forme dessinée : kLfoDesignSteps marches
    };

    inline constexpr int kNumLfoWaves = 8;

    // Déclenchement par les trigs Sample qui démarrent une note.
    enum class LfoTrigMode
    {
        Free = 0, // ne redémarre jamais : phase calée sur la position du morceau (ou l'horloge)
        Trig = 1, // redémarre à la phase de départ à chaque trig
        Hold = 2, // tourne librement ; sa valeur est prise au trig et tenue jusqu'au suivant
        One = 3,  // redémarre au trig, fait un cycle puis s'arrête à la fin
        Half = 4, // idem, un demi-cycle
    };

    inline constexpr int kNumLfoTrigModes = 5;

    // Multiplicateur : 0..11 = x1..x2048 calé sur le tempo ; 12..23 = idem à un tempo fixe de
    // kLfoFixedBpm (vitesse en Hz, indépendante du morceau).
    inline constexpr int kNumLfoMults = 24;
    inline constexpr int kLfoMultsPerMode = 12;
    inline constexpr double kLfoFixedBpm = 120.0;

    constexpr bool lfoMultIsFixed (int mult) noexcept { return mult >= kLfoMultsPerMode; }
    constexpr int lfoMultFactor (int mult) noexcept { return 1 << (mult % kLfoMultsPerMode); }

    // Cycles par noire : vitesse x multiplicateur / 512 (vitesse 16 x8 = un cycle par mesure de 4/4).
    double lfoCyclesPerQuarter (double speed, int mult) noexcept;

    // Écart de la destination pour une profondeur de 1 et une onde à 1 : la demi-plage du paramètre
    // (Pitch 24 demi-tons, Volume 0.5, Pan 1, résonance 0.5, gains 18 dB, Start et Length 0.5,
    // réglages d'effet 0.5) ;
    // en octaves pour la coupure (5), la profondeur d'enveloppe (8) et Rate (2).
    double lfoDestSpan (LfoDest dest) noexcept;

    // Réglages d'un LFO, tirés des paramètres de la part et des p-locks.
    struct LfoSettings
    {
        LfoDest dest = LfoDest::Off;
        LfoWave wave = LfoWave::Triangle;
        LfoTrigMode trig = LfoTrigMode::Free;
        double speed = 16.0;
        int mult = 3;
        double phase = 0.0; // phase de départ, fraction de cycle
        double depth = 0.0;

        bool isActive() const noexcept { return dest != LfoDest::Off && depth != 0.0; }
        bool operator== (const LfoSettings&) const = default;
    };

    using LfoDesign = std::array<float, model::kLfoDesignSteps>;

    // Un instant : échantillon absolu (compté par le moteur depuis prepare), position musicale à cet
    // échantillon, tempo et fréquence d'échantillonnage.
    struct LfoTime
    {
        std::int64_t sample = 0;
        double ppq = 0.0;
        double bpm = 120.0;
        double sampleRate = 48000.0;
    };

    // Valeur de la forme à la phase p (0..1, 1 compris : fin du cycle). randomKey : tirage de RND.
    double lfoWaveValue (LfoWave wave, double p, std::uint64_t randomKey, const LfoDesign& design) noexcept;

    // Un LFO. Sa valeur est une fonction de l'instant (pas d'accumulation par échantillon) : le
    // résultat ne dépend pas de la taille des blocs, et seulement de +, -, *, /, floor et des
    // fonctions de voice::VoiceMath (rendu identique en Debug et Release).
    //   FREE, HOLD : cycles = position (noires) x cycles par noire ; multiplicateur fixe : cycles =
    //     échantillon x fréquence / fs. À l'arrêt du transport, un LFO calé sur le tempo se fige.
    //   TRIG, ONE, HALF : cycles écoulés depuis le dernier trig, (échantillon - ancre) x pas, l'ancre
    //     étant reprise quand le pas change (vitesse, multiplicateur ou tempo).
    // Thread audio : tout est noexcept, sans allocation.
    class Lfo
    {
    public:
        void reset (std::uint64_t seed) noexcept;
        void set (const LfoSettings& settings, const LfoTime& now) noexcept;
        void trigger (const LfoTime& now, std::uint64_t trigKey, const LfoDesign& design) noexcept;
        void retime (const LfoTime& now) noexcept; // tempo changé

        // Forme seule (-1..+1 ou 0..1), sans la profondeur.
        double value (const LfoTime& t, const LfoDesign& design) const noexcept;

        const LfoSettings& settings() const noexcept { return current; }

    private:
        double increment (const LfoTime& t) const noexcept;
        double elapsed (const LfoTime& t) const noexcept;
        double freeCycles (const LfoTime& t) const noexcept;
        double freeValue (const LfoTime& t, const LfoDesign& design) const noexcept;
        double shape (double phase, bool endOfCycle, std::uint64_t key, const LfoDesign& design) const noexcept;
        void anchor (const LfoTime& now) noexcept;

        LfoSettings current;
        std::uint64_t seed = 1;
        std::uint64_t trigKey = 0;
        std::int64_t refSample = 0;
        double refCycles = 0.0;
        double refIncrement = 0.0;
        double held = 0.0;
    };
}
