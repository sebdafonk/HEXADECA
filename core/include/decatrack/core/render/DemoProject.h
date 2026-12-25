#pragma once

#include "../model/Project.h"

namespace decatrack::render
{
    // Projet de démonstration pour le banc de rendu (bank 0, pattern 0, 16 pas, 120 BPM) :
    //   T1 : pas 0, 4, 8, 12          T2 : pas 4, 12
    //   T3 : pas 2, 6, 10, 14         T4 : pas 3, 11, p-lock Pitch +7
    //   T5 : pas 7, p-lock Pan -1     T6 : pas 14, trig Lock seul (muet)
    //   T7 : pas 0, Volume de la part à 0.5
    //   dernière piste (T<kNumTracks>) : pas 15, p-lock Volume 0.25
    // Les autres pistes sont muettes. Sert aux tests de référence et à l'outil decatrack_render.
    model::Project makeDemoProject();
}
