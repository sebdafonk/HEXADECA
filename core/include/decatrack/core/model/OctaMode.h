#pragma once

#include "Project.h"

// Mode « Octatrack behaviour » (réglage du projet, désactivé par défaut) : T1 à T8 sont des pistes
// audio, T9 à T16 des pistes MIDI, et T8 est la piste master (docs/decisions/mode-octatrack.md).
namespace decatrack::model
{
    // Son d'une piste que rien n'a réglée, et part que rien n'a réglée : en mode actif, les pistes
    // T9 à T16 y sont en machine MIDI. octa == false : TrackSound {} et Part {}.
    const TrackSound& layoutDefaultSound (bool octa, int track) noexcept;
    const Cow<Part>& layoutDefaultPart (bool octa);

    // Remplace par le son par défaut du mode chaque piste jamais réglée d'une part à coller ou à
    // charger (machine FLEX par défaut, aucune scène) : elle suit la répartition du projet.
    Part conformBlankTracks (Part part, bool octa);

    // Met le mode. Activation : la piste master de la dernière piste passe sur T8 si T8 est libre (ni
    // son réglé, ni scène, ni trig, dans tout le projet) ; les pistes T9 à T16 jamais réglées (son par
    // défaut, ni scène, ni trig dans les patterns qui jouent leur part) passent en machine MIDI ; les
    // autres ne sont pas touchées. Désactivation : les pistes MIDI restées vierges et sans trig
    // redeviennent FLEX, et la master revient sur la dernière piste si elle en venait ; si cette piste
    // a été réglée entre-temps, elle reste telle quelle et la piste master est désactivée.
    void setOctaMode (Project& project, bool enabled);

    // Le mode et la répartition de T9 à T16 seuls, sans toucher à la piste master : lecture d'un
    // fichier (ses pistes sont déjà à leur place).
    void applyOctaLayout (Project& project, bool enabled);
}
