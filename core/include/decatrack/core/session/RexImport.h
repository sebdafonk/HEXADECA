#pragma once

#include "PatternEditing.h"

#include <cstdint>
#include <string>
#include <vector>

namespace decatrack::session
{
    // Import d'une boucle REX2 (.rx2, voir external/RexFile) : conversion en WAV + .ot à côté du fichier,
    // puis, au choix, un trig par slice sur une piste. Thread message seulement.

    struct RexLoopInfo
    {
        std::string wavFile;              // UTF-8
        double bpm = 0.0;                 // voir external::RexLoop::bpm
        int quarters = 0;                 // durée en noires
        std::int64_t frames = 0;
        std::vector<std::int64_t> starts; // début de chaque slice, en trames (au plus kMaxSlices)
        std::vector<bool> muted;          // slice coupée dans le fichier : pas de trig
        int droppedSlices = 0;            // au-delà de kMaxSlices : réunies à la dernière
    };

    bool isRexFile (const std::string& utf8File);

    // Écrit « nom.wav » (24 bits) et « nom.ot » (slices, tempo) à côté du .rx2 ; un WAV de ce nom au
    // contenu différent est laissé en place (« nom rex 01.wav »). Un import identique réutilise les
    // fichiers et ne touche pas au .ot. false : lecture ou écriture impossible, error dit pourquoi.
    bool convertRexFile (const std::string& utf8File, RexLoopInfo& out, std::string& error);

    struct RexTrig
    {
        int step = 0;
        int microTiming = 0; // 1/24 de pas
        int slice = 1;       // 1..kMaxSlices
        int count = 1;       // slices jouées à la suite (deux slices sur le même pas)
    };

    struct RexPlacement
    {
        int steps = 0;                                          // longueur de la piste
        model::PatternScale scale = model::PatternScale::One;   // vitesse de la piste
        std::vector<RexTrig> trigs;
    };

    // Un pas par double-croche ; une boucle de plus de kMaxSteps pas passe en croches, noires ou blanches.
    // false : la boucle ne tient pas dans un pattern.
    bool planRexTrigs (const RexLoopInfo& loop, RexPlacement& out);

    // Réglages du son de la piste pour jouer une boucle découpée : SLIC sur la slice 1, SLEN 1, Gate au
    // maximum (la slice joue jusqu'au bout), début et longueur entiers.
    void prepareRexTrack (model::Project& project, PatternRef ref, int track);

    bool trackHasTrigs (const model::Project& project, PatternRef ref, int track);

    // Remplace les pas de la piste. Pattern vide : il prend la longueur et la vitesse de la boucle ;
    // sinon la piste seule. Le swing du pattern est neutralisé sur la piste (il est dans le micro-timing).
    void applyRexTrigs (model::Project& project, PatternRef ref, int track, const RexPlacement& placement);
}
