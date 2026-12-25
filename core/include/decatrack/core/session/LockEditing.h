#pragma once

#include "PatternEditing.h"

namespace decatrack::session
{
    // Édition des p-locks (module 2.1). Fonctions pures sur un Project, à appeler dans
    // ProjectSession::perform (thread message). Piste, pas ou paramètre invalide : rien, false.
    //
    // Règles :
    //   - un lock posé sur un pas vide en fait un trig Lock (sans note) : il change la note en
    //     cours de la piste (Pitch, Volume, Pan ; voir SamplerProcessor) sans la redéclencher ;
    //   - un trig Lock sans plus aucun lock redevient un pas vide (sans condition ni micro-timing) ;
    //   - un trig Sample garde son trig quand on lui enlève ses locks.

    // Pas valide de la piste (0..kMaxSteps-1) et paramètre valide.
    bool isValidLockTarget (int track, int step, model::ParamId id) noexcept;

    // Valeur jouée par le pas : son lock s'il existe, sinon la valeur de la part du pattern.
    float stepParamValue (const model::Project& project, PatternRef ref, int track, int step, model::ParamId id);

    bool isLocked (const model::Project& project, PatternRef ref, int track, int step, model::ParamId id);
    bool hasLocks (const model::Project& project, PatternRef ref, int track, int step);

    // Pose ou remplace le lock (valeur bornée par clampParam). Pas vide : devient un trig Lock.
    bool setStepLock (model::Project& project, PatternRef ref, int track, int step, model::ParamId id, float value);

    // Enlève un lock, ou tous ceux du pas. true si quelque chose a changé.
    bool clearStepLock (model::Project& project, PatternRef ref, int track, int step, model::ParamId id);
    bool clearStepLocks (model::Project& project, PatternRef ref, int track, int step);
}
