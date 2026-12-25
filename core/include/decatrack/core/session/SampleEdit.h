#pragma once

#include "../model/SampleSetup.h"
#include "../render/AudioBuffer.h"

#include <cstdint>

namespace decatrack::session
{
    // Édition de l'audio d'un sample (éditeur de sample, page EDIT). Hors thread audio. Les fonctions
    // travaillent sur une copie décodée ; les fichiers d'origine ne sont jamais modifiés (voir
    // SampleSaving.h : le résultat devient un nouveau fichier).

    struct FrameRange
    {
        std::int64_t first = 0, last = 0; // [first, last)
        std::int64_t length() const noexcept { return last > first ? last - first : 0; }
    };

    // Sélection donnée en fractions du sample, bornée ; au moins une trame si le sample n'est pas vide.
    FrameRange rangeOf (const render::MultiChannelBuffer& audio, float start, float end) noexcept;

    void reverseRange (render::MultiChannelBuffer& audio, FrameRange range) noexcept;
    void fadeInRange (render::MultiChannelBuffer& audio, FrameRange range) noexcept;  // rampe linéaire 0 -> 1
    void fadeOutRange (render::MultiChannelBuffer& audio, FrameRange range) noexcept; // rampe linéaire 1 -> 0
    void gainRange (render::MultiChannelBuffer& audio, FrameRange range, float gain) noexcept;

    // Monte la sélection jusqu'à 0 dBFS ; false si elle est muette.
    bool normaliseRange (render::MultiChannelBuffer& audio, FrameRange range) noexcept;

    // Copie des trames de la sélection.
    render::MultiChannelBuffer extractRange (const render::MultiChannelBuffer& audio, FrameRange range);

    // Supprime la sélection si elle touche le début ou la fin du sample (jamais le milieu) ; kept reçoit
    // la partie gardée, en trames de audio. false : sélection au milieu, vide ou totale.
    bool deleteAtEdge (const render::MultiChannelBuffer& audio, FrameRange range, render::MultiChannelBuffer& out, FrameRange& kept);

    // Réglages d'un sample dont on ne garde que [from, to[ (fractions de l'ancien) : slices recalées et
    // ramenées dans la partie gardée (celles qui en sortent entièrement disparaissent), trim et boucle
    // remis à zéro. Gain, modes et tempo restent.
    model::SampleSetup cropSetup (const model::SampleSetup& setup, float from, float to);
}
