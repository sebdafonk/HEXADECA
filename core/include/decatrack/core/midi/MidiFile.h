#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Écriture d'un fichier MIDI standard (module 2.13), sans JUCE. Hors thread audio.
namespace decatrack::midifile
{
    inline constexpr int kTicksPerQuarter = 960;

    struct Note
    {
        std::int64_t start = 0;  // en ticks depuis le début du fichier
        std::int64_t length = 1; // au moins 1
        int note = 60;           // 0..127
        int velocity = 100;      // 1..127

        bool operator== (const Note&) const = default;
    };

    struct Track
    {
        std::string name;
        int channel = 1; // 1..16
        std::vector<Note> notes; // triées par début

        bool operator== (const Track&) const = default;
    };

    struct TempoPoint
    {
        std::int64_t tick = 0;
        double bpm = 120.0;

        bool operator== (const TempoPoint&) const = default;
    };

    struct Sequence
    {
        std::string name;
        std::vector<TempoPoint> tempos; // le premier au tick 0
        std::vector<Track> tracks;
        std::int64_t length = 0; // durée en ticks : la fin de chaque piste (longueur de boucle)

        int numNotes() const noexcept;
    };

    // singleTrack : format 0 (tempo et notes dans un seul bloc), sinon format 1 (un bloc de tempo,
    // puis un par piste). À un même instant, les note off précèdent les note on.
    std::vector<std::uint8_t> writeMidiFile (const Sequence& sequence, bool singleTrack);
}
