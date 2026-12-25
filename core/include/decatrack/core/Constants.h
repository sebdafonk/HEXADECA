#pragma once

#include <cstddef>

namespace decatrack
{
    // Nombre de pistes audio. Ne JAMAIS écrire 16 (ou 8) en dur ailleurs : utiliser cette constante.
    inline constexpr int kNumTracks = 16;

    // Canaux par bus (stéréo partout).
    inline constexpr int kChannelsPerBus = 2;

    // Bus de sortie : index 0 = mix principal, index 1..kNumTracks = sortie séparée de la piste (index - 1),
    // puis la sortie Cue (pré-écoute des pistes dont le bouton CUE est allumé).
    inline constexpr int kMainOutputBus = 0;
    inline constexpr int kCueOutputBus = 1 + kNumTracks;
    inline constexpr int kNumOutputBuses = 2 + kNumTracks;
    inline constexpr int kNumOutputChannels = kNumOutputBuses * kChannelsPerBus;
    // Mix principal et sorties de pistes, sans la Cue : disposition d'avant la Cue, celle des rendus de référence.
    inline constexpr int kNumTrackBusChannels = kCueOutputBus * kChannelsPerBus;

    // Entrées audio : deux bus stéréo. « Input » (module 2.10) porte A (gauche) et B (droite) ; « Input CD »
    // (2026-12-18, inactif par défaut) porte C et D. Canaux du noyau : A, B, C, D dans cet ordre.
    inline constexpr int kNumInputPairs = 2;
    inline constexpr int kNumInputChannels = kNumInputPairs * kChannelsPerBus;

    constexpr int trackOutputBus (int trackIndex) noexcept { return 1 + trackIndex; }

    // Sortie MIDI : un seul port (16 canaux). Chaque piste a son canal, par défaut T1 -> 1 ... T16 -> 16.
    // Les trigs de la piste y sont envoyés en notes (seq::Sequencer ; canal réglable dans model::Project).
    inline constexpr int kNumMidiChannels = 16;
    constexpr int defaultTrackMidiChannel (int trackIndex) noexcept { return 1 + trackIndex; }

    static_assert (kNumTracks <= kNumMidiChannels, "chaque piste doit avoir son propre canal MIDI");

    // Slots de samples d'un projet (décidé le 2026-12-11) : deux listes séparées. Une piste Flex
    // désigne un slot Flex (sample entier en RAM), une piste Static un slot Static (streaming disque).
    inline constexpr int kNumFlexSlots = 128;
    inline constexpr int kNumStaticSlots = 128;

    // Recorders (module 2.9) : un par piste (R1..R16), en RAM. Ils prolongent la liste Flex : le slot
    // kNumFlexSlots + t joue ce que le recorder de la piste t a enregistré. Sans fichier.
    inline constexpr int kNumRecorderSlots = kNumTracks;
    constexpr int recorderSlot (int track) noexcept { return kNumFlexSlots + track; }
    constexpr bool isRecorderSlot (int slot) noexcept { return slot >= kNumFlexSlots && slot < kNumFlexSlots + kNumRecorderSlots; }
    constexpr int recorderOfSlot (int slot) noexcept { return isRecorderSlot (slot) ? slot - kNumFlexSlots : -1; }

    // Canaux gardés d'un fichier audio : les pistes sont stéréo, un fichier multicanal est réduit
    // à ses deux premiers canaux (un fichier mono reste mono).
    inline constexpr int kMaxSampleChannels = kChannelsPerBus;

    // Voix par piste (module 1.2) : une note à la fois, plus une voix qui s'éteint en fondu court
    // quand un nouveau trig coupe la précédente. Chaque voix a son flux Static.
    inline constexpr int kVoicesPerTrack = 2;

    // Budget RAM par défaut des samples Flex (cache partagé), réglable : 1 Gio.
    inline constexpr std::size_t kDefaultFlexBudgetBytes = std::size_t { 1 } << 30;

    static_assert (kNumTracks > 0 && kNumTracks <= 16, "kNumTracks doit rester entre 1 et 16");
    static_assert (kNumOutputChannels == 36, "16 pistes stéréo + mix principal + Cue = 36 canaux");
}
