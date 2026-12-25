#pragma once

#include "MidiFile.h"
#include "../model/Project.h"

#include <string>
#include <vector>

// Export d'un pattern ou d'une chaîne en notes MIDI (module 2.13). Le séquenceur joue hors ligne,
// un échantillon valant un tick : grille, échelle, swing, micro-timing, conditions, Gate,
// monophonie et notes sont exactement ceux de la lecture. Hors thread audio.
namespace decatrack::midifile
{
    // Piste découpée en slices : une note par slice, à partir de C1 (slice 1 = 36).
    inline constexpr int kSliceBaseNote = 36;

    inline constexpr int kAllTracks = -1;
    inline constexpr int kAutoCycles = 0;
    inline constexpr int kMaxExportCycles = 16;

    struct ExportOptions
    {
        std::vector<int> patterns { 0 }; // identifiants globaux : un pattern, ou une chaîne
        int track = kAllTracks;
        int cycles = kAutoCycles;        // passages du pattern (ou de la chaîne), au plus kMaxExportCycles
        bool fill = false;               // conditions FILL
        float crossfader = 0.0f;         // scènes (les côtés coupés viennent du projet)
    };

    // Passages nécessaires pour dérouler conditions et polymétrie (1..kMaxExportCycles) : tours des
    // a:b et des pistes plus longues ou plus courtes, 2 avec 1ST, au moins 4 avec une probabilité.
    int autoCycles (const model::Project& project, const std::vector<int>& patterns, int track = kAllTracks);

    // Une piste par piste audio qui joue au moins une note. Les trigs Lock et d'enregistrement ne
    // donnent pas de note ; mute et solo n'enlèvent rien, comme la sortie MIDI.
    Sequence exportSequence (const model::Project& project, const ExportOptions& options);

    // Nom de fichier proposé, sans extension : « Projet - A01 », « Projet - A01 T3 »,
    // « Projet - chaine ».
    std::string exportName (const std::string& project, const ExportOptions& options);
}
