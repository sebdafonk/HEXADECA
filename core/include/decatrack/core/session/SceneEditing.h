#pragma once

#include "BankEditing.h"
#include "../model/SceneMorph.h"

// Édition des scènes (module 2.7). Fonctions pures sur un Project, à appeler dans
// ProjectSession::perform (thread message). Les scènes sont celles de la part (bank, part) ; bank,
// part, scène, côté, piste ou paramètre invalide : rien, false.
namespace decatrack::session
{
    // Scène (0..kNumScenes - 1) posée sur un côté du crossfader.
    int sideScene (const model::Project& project, int bank, int part, int side);
    bool assignScene (model::Project& project, int bank, int part, int side, int scene);

    // Valeur que la scène donne au paramètre : son lock s'il existe, sinon la valeur de la part.
    float sceneParamValue (const model::Project& project, int bank, int part, int scene, int track, model::ParamId id);
    bool isSceneLocked (const model::Project& project, int bank, int part, int scene, int track, model::ParamId id);
    bool sceneUsed (const model::Project& project, int bank, int part, int scene); // au moins un lock

    // Pose ou remplace un lock (valeur bornée). true si changement.
    bool setSceneLock (model::Project& project, int bank, int part, int scene, int track, model::ParamId id, float value);

    // Enlève un lock, tous ceux d'une piste, ou toute la scène. true si quelque chose a changé.
    bool clearSceneLock (model::Project& project, int bank, int part, int scene, int track, model::ParamId id);
    bool clearSceneTrack (model::Project& project, int bank, int part, int scene, int track);
    bool clearScene (model::Project& project, int bank, int part, int scene);

    void copyScene (const model::Project& project, int bank, int part, int scene, Clipboard& clipboard);
    bool pasteScene (model::Project& project, int bank, int part, int scene, const Clipboard& clipboard);
}
