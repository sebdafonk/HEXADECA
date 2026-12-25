#pragma once

#include "../model/Part.h"
#include "../model/Pattern.h"

#include <array>
#include <cstdint>

// Machine MIDI : reglages d'un trig (part + p-locks), gammes de l'arpegiateur.
namespace decatrack::midi
{
    // Reglages lus au depart d'un trig MIDI. -1 = OFF pour les controles et le programme.
    struct MidiSettings
    {
        int channel = 0;          // 1..16, 0 : la piste n'envoie rien
        int note = 60;
        int velocity = 100;       // 0 : pas de note
        double lenSteps = 1.0;    // en pas ; infinite : jusqu'au trig suivant
        bool infinite = false;
        std::array<int, 3> offsets {}; // NOT2..NOT4, 0 = absente
        int transpose = 0;
        bool legato = false;
        model::ArpModeType mode = model::ArpModeType::Off;
        int speed = 6;            // en 1/24 de noire (un pas = 6 a l'echelle 1x)
        int range = 1;            // octaves
        int noteLen = 6;          // 1/24 de noire
        int arpLength = 16;
        unsigned mask = 0xFFFF;   // pas d'arpegiateur actifs
        std::array<int, model::kNumArpSteps> stepOffsets {};
        int scale = 0;
        int root = 0;
        std::array<int, model::kNumMidiCtrls> ctrl {}; // pitch bend, aftertouch, CC1..CC10 : -1 = OFF
        std::array<int, model::kNumMidiCcs> ccNumbers {};

        bool operator== (const MidiSettings&) const = default;
    };

    // Valeurs du son (part) puis du pas (p-locks) ; trackChannel : canal de la piste (canal 0 = celui-la).
    MidiSettings midiSettings (const model::TrackSound& sound, const model::Step& step, int trackChannel) noexcept;

    // Note ramenee a la gamme (vers le bas) ; scale 0 : inchangee. Resultat borne a 0..127.
    int snapToScale (int note, int scale, int root) noexcept;

    // Jeu sur les pistes a sample (CHROM, clavier MIDI), en demi-tons autour du sample (0 = do).
    // snapSemitones : clavier MIDI, une touche hors gamme descend sur la note de gamme.
    // foldedSemitones : pads CHROM replies, le pad key (0 : la tonique) joue la key-ieme note de la gamme.
    // scale 0 : inchange.
    int snapSemitones (int semitones, int scale, int root) noexcept;
    int foldedSemitones (int key, int scale, int root) noexcept;

    const char* arpScaleName (int scale) noexcept; // "OFF", "MAJ"...
    const char* arpModeName (int mode) noexcept;   // "OFF", "TRUE", "UP", "DOWN", "CYCL", "SHFL", "RAND"
}
