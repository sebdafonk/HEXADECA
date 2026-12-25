#pragma once

#include "../Constants.h"
#include "../model/TrigCondition.h"

#include <array>
#include <cstdint>

namespace decatrack::seq
{
    // Évaluation des conditions de trig (module 2.2), dans l'ordre où les trigs tombent.
    //
    //   FILL / !FILL : mode Fill (setFill, piloté par l'UI) actif / inactif.
    //   PRE / !PRE   : résultat de la dernière condition évaluée sur la même piste (faux au départ).
    //   NEI / !NEI   : idem sur la piste voisine, la précédente (T2 regarde T1...) ; T1 n'a pas de
    //                  voisine : NEI faux, !NEI vrai.
    //   1ST / !1ST   : la piste est dans son premier tour depuis le départ de la lecture (ou le
    //                  dernier saut de l'hôte) : floor (tick / longueur) == floor (tick de départ / longueur).
    //   a %          : tirage pseudo-aléatoire sans état, fonction de (piste, tick) : même résultat
    //                  à chaque rendu du même passage (rendus et bounces reproductibles), différent
    //                  à chaque tour puisque le tick est absolu.
    //   a:b          : tour n de la piste = floor (tick / longueur), calé sur le début du morceau
    //                  comme la grille ; vrai si n mod b == a - 1.
    //
    // Mémoire PRE/NEI : chaque condition évaluée, sauf PRE, !PRE, NEI, !NEI (et sauf « aucune »),
    // y écrit son résultat. Thread audio : noexcept, sans allocation.
    class ConditionState
    {
    public:
        void reset() noexcept { lastResult = {}; }

        void setFill (bool active) noexcept { fill = active; }
        bool fillActive() const noexcept { return fill; }

        // trackLength : longueur de la piste (1..kMaxSteps) ; startTick : premier tick joué depuis le
        // départ ou le dernier saut. commit : false pour ne pas changer la mémoire de PRE et NEI.
        bool evaluate (model::TrigCondition condition, int track, std::int64_t tick, int trackLength,
                       std::int64_t startTick, bool commit = true) noexcept;

        // Tirage d'une probabilité : 0..99, fonction pure de (piste, tick).
        static int randomPercent (int track, std::int64_t tick) noexcept;

        // Tour d'une piste : floor (tick / longueur).
        static std::int64_t iteration (std::int64_t tick, int trackLength) noexcept;

    private:
        bool fill = false;
        std::array<bool, kNumTracks> lastResult {};
    };
}
