#pragma once

#include <decatrack/core/Constants.h>
#include <decatrack/core/model/Params.h>

#include <cstdint>

// Clavier MIDI : ses notes font ce que font les pads CHROM, SLICE et SLOT (SamplerKeyboard.cpp).
namespace decatrack::render
{
    enum class KeyboardAction : std::uint8_t { Chrom, Slice, Slot };

    // Réglage donné par l'interface : canal choisi par la machine, piste et pads affichés.
    struct KeyboardSetup
    {
        static constexpr int kOff = 0;
        static constexpr int kTrackChannels = kNumMidiChannels + 1; // chaque piste sur son canal (CH du mixer)

        int channel = kOff; // kOff, 1..16 : canal commun, qui joue la piste choisie ; ou kTrackChannels
        int track = 0;      // piste choisie
        KeyboardAction action = KeyboardAction::Chrom;
        int slot = 0;       // 1.. : slot de la piste choisie à la place de celui de la part (verrou du pas) ; 0 : part
        int autoChannel = kOff; // AUTO CHANNEL : ses notes jouent la piste choisie, même avec channel = kTrackChannels
    };

    // Note qui a sonné, rendue à l'interface (verrou du pas sélectionné, message).
    struct KeyboardNote
    {
        int track = 0;
        KeyboardAction action = KeyboardAction::Chrom;
        int value = 0; // demi-tons (Chrom), numéro de slice (Slice), slot 0.. (Slot)
    };

    // Enregistrement des notes sur les pas (SamplerNoteRecord.cpp), rendu à l'interface qui l'écrit
    // dans le projet (session::applyRecordedNote) : une note au note on, sa durée au note off.
    struct RecordedNote
    {
        enum class Kind : std::uint8_t { Note, Length };

        Kind kind = Kind::Note;
        int patternId = 0;
        int track = 0;
        int step = 0; // pas de la piste, le plus proche de l'instant de la note
        model::ParamId param = model::ParamId::Pitch; // Note : Pitch, Slice ou SampleLock
        float value = 0.0f;    // Note : demi-tons, n° de slice ou slot 0.. ; Length : durée en pas
        float volume = 1.0f;   // Note : vélocité / 127 ; négatif : celui de la part (touche de jeu)
        int microTiming = 0;   // Note : écart au pas, en 1/24 ; l'appelant le met à 0 pour quantifier
        bool fromPads = false; // clavier (KEYS) : Pitch relatif à la part, durée seulement si plus longue que Gate
        int retrigCount = 0;       // Length : reprises d'un pad RETRIGS tenu, 0 : aucune
        float retrigSteps = 1.0f;  // Length : leur intervalle en pas
    };
}
