#pragma once

#include "MidiSettings.h"
#include "../Constants.h"
#include "../seq/MidiEventBuffer.h"

#include <array>
#include <cstdint>

namespace decatrack::midi
{
    // Machine MIDI (d'apres le sequenceur MIDI du manuel d'origine, chapitre 15) : une piste qui ne
    // produit aucun son et envoie ses trigs en MIDI : accord de 4 notes au plus (NOTE, NOT2..NOT4),
    // vitesse, longueur, arpegiateur (modes, vitesse, octaves, legato, sequence de 16 pas, gamme),
    // pitch bend, aftertouch et 10 CC (CTRL1 / CTRL2), changement de bank et de programme.
    //
    // Thread audio : tout est prealloue, noexcept, sans allocation. Les temps sont des echantillons
    // absolus (horloge du moteur) ; les messages sortent avec un offset dans le bloc (beginBlock).
    // Les appels vont dans l'ordre du temps : runUntil (t) avant tout trig a t, puis runUntil de la
    // fin du bloc.
    class MidiMachine
    {
    public:
        static constexpr std::int64_t kNever = INT64_MAX;

        void reset() noexcept;
        void beginBlock (std::int64_t blockClock) noexcept { blockStart = blockClock; }

        // Envoie les fins de notes et les notes arpegiees dues a l'instant clock (inclus).
        void runUntil (std::int64_t clock, seq::MidiEventBuffer& out) noexcept;

        // Un trig. velocity : celle des reglages, deja modulee. samplesPerStep : duree d'un pas.
        void trig (int track, std::int64_t clock, double samplesPerStep, const MidiSettings& settings, int velocity,
                   seq::MidiEventBuffer& out) noexcept;

        // Controles : base = valeur du trig (p-locks compris) ; observePart : la valeur de la part
        // a change (reglage a la main) : elle devient la base ; modulate : decalages des LFO (dest. 1..12).
        void setControls (int track, const MidiSettings& settings) noexcept;
        void observePart (int track, const MidiSettings& partSettings) noexcept;
        void modulate (int track, const std::array<double, model::kNumMidiCtrls>& offsets) noexcept;
        void sendControls (int track, std::int64_t clock, seq::MidiEventBuffer& out) noexcept;

        // Bank, sub-bank et programme : envoyes quand key (part) change ou apres resetSent.
        void setup (int track, std::int64_t clock, int key, int channel, int bank, int subBank, int program,
                    seq::MidiEventBuffer& out) noexcept;
        void resetSent() noexcept;

        // Fin de toutes les notes (arret, changement de machine).
        void stopTrack (int track, std::int64_t clock, seq::MidiEventBuffer& out) noexcept;
        void stopAll (std::int64_t clock, seq::MidiEventBuffer& out) noexcept;

        bool isActive (int track) const noexcept;

    private:
        static constexpr int kMaxHeld = 12;
        static constexpr int kMaxOrder = 8;

        struct Held
        {
            bool on = false;
            int channel = 1;
            int note = 0;
            std::int64_t offAt = kNever;
        };

        struct Arp
        {
            bool active = false;
            std::int64_t start = 0;
            std::int64_t nextAt = kNever;
            std::int64_t endAt = kNever;
            std::int64_t noteLenSamples = 1;
            double period = 1.0;
            int count = 0;
            int channel = 1, velocity = 100;
            bool legato = false;
            model::ArpModeType mode = model::ArpModeType::Off;
            int range = 1, transpose = 0, length = 16, scale = 0, root = 0;
            unsigned mask = 0xFFFF;
            std::array<int, model::kNumArpSteps> stepOffsets {};
            std::array<int, 4> base {};
            int numBase = 0;
            std::array<int, kMaxOrder> order {};
            int orderLen = 0, pos = 0, octave = 0;
        };

        struct Track
        {
            std::array<Held, kMaxHeld> held {};
            Arp arp;
            std::uint32_t rng = 0x9E3779B9u;
            int channel = 1;
            std::array<int, model::kNumMidiCtrls> base {};
            std::array<int, model::kNumMidiCtrls> partSeen {};
            std::array<double, model::kNumMidiCtrls> mod {};
            std::array<int, model::kNumMidiCtrls> sent {};
            std::array<int, model::kNumMidiCcs> ccNumbers {};
            int setupKey = -1, setupChannel = 0;
        };

        std::array<Track, kNumTracks> tracks {};
        std::int64_t blockStart = 0;

        int offsetOf (std::int64_t t) const noexcept;
        void noteOn (Track& tr, std::int64_t t, int channel, int note, int velocity, std::int64_t offAt, seq::MidiEventBuffer& out) noexcept;
        void noteOff (Held& h, std::int64_t t, seq::MidiEventBuffer& out) noexcept;
        void startArp (Track& tr, std::int64_t clock, double samplesPerStep, const MidiSettings& s, const int* chord, int n, int velocity) noexcept;
        void arpTick (Track& tr, std::int64_t t, seq::MidiEventBuffer& out) noexcept;
        static int nextArpNote (Track& tr) noexcept;
        static std::uint32_t nextRandom (Track& tr) noexcept;
        static void shuffle (Track& tr) noexcept;
    };
}
