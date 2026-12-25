#pragma once

#include "../Constants.h"
#include "../model/Project.h"

#include <array>
#include <cstdint>

namespace decatrack::mix
{
    // dB -> gain linéaire, déterministe (voice::semitoneRatio : pas de pow de la bibliothèque C).
    // 0 dB donne exactement 1 ; model::kMixLevelMinDb et en dessous donnent 0 (silence).
    float decibelsToGain (float db) noexcept;

    struct StereoGains
    {
        float left = 1.0f;
        float right = 1.0f;
    };

    // Balance d'une source stéréo : au centre, gain 1 des deux côtés (le Pan de la note a déjà fait
    // sa loi à puissance constante) ; vers la droite, seul le côté gauche baisse, linéairement
    // (balance +1 : gauche 0, droite 1), et inversement.
    StereoGains balanceGains (float balance) noexcept;

    // Bit t de activeTrackOutputs : sortie séparée de la piste t activée par l'hôte (mode Auto).
    // L'hôte, pas le banc ni le standalone : leurs sorties séparées existent toutes, mais une piste
    // en Auto y va en plus du mix (rien n'est retiré du mix principal).
    constexpr std::uint32_t trackOutputBit (int track) noexcept { return std::uint32_t { 1 } << track; }

    static_assert (kNumTracks <= 32, "un bit par piste dans un std::uint32_t");

    struct Routes
    {
        bool main = true;
        bool separate = true;
    };

    Routes resolveRouting (model::TrackRouting routing, bool outputActiveInHost) noexcept;

    // Gains cibles d'une piste, en sortie de voix (avant le master pour le mix principal).
    //   fader     = audible x niveau x balance     (audible : ni mute, ni écartée par un solo)
    //   main      = fader si la piste va au mix, sinon 0
    //   separate  = fader (après fader) ou audible (avant fader) si elle va à sa sortie, sinon 0
    //   meter     = fader : le vu-mètre de piste montre le signal après fader, quel que soit le routage
    //   feed      = niveau x balance x (1 - mute) si la piste suivante la prend (Neighbor), sinon 0
    //   cue       = 0 sans CUE ; avec CUE : niveau Cue (avant fader : mute, solo, niveau et balance
    //               ignorés, pour entendre une piste coupée) ou niveau Cue x fader (après fader)
    struct TrackTargets
    {
        StereoGains main;
        StereoGains separate;
        StereoGains meter;
        StereoGains feed { 0.0f, 0.0f };
        StereoGains cue { 0.0f, 0.0f };
    };

    struct MixTargets
    {
        std::array<TrackTargets, kNumTracks> tracks {};
        float master = 1.0f;
    };

    // Solo cumulable : dès qu'une piste est en solo, les pistes sans solo se taisent. Mute l'emporte
    // sur solo. Mute et solo agissent sur le mix et sur les sorties séparées (avant ou après fader).
    //
    // chainedTracks (module 2.10) : bit t = la piste t prend la piste t - 1 (machine Neighbor ; bit 0
    // sans effet). La piste prise quitte le mix principal (sa sortie séparée reste), et le solo d'une
    // piste de la chaîne vaut pour la dernière : solo sur une source ou sur une Neighbor, on entend
    // la chaîne.
    MixTargets computeMixTargets (const model::Project& project, std::uint32_t activeTrackOutputs,
                                  std::uint32_t chainedTracks = 0) noexcept;
}
