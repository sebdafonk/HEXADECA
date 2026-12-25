#pragma once

#include "PatternEditing.h"

#include <string>

namespace decatrack::session
{
    // Édition des conditions de trig et du micro-timing (module 2.2). Fonctions pures sur un
    // Project, à appeler dans ProjectSession::perform (thread message).
    //
    // Règles : seul un pas qui a un trig (Sample ou Lock) prend une condition ou un micro-timing ;
    // sur un pas vide, rien ne change (false). Effacer le trig efface aussi condition et
    // micro-timing (toggleTrig, LockEditing).

    model::TrigCondition stepCondition (const model::Project& project, PatternRef ref, int track, int step);
    int stepMicroTiming (const model::Project& project, PatternRef ref, int track, int step);

    // Pose ou enlève le trig d'enregistrement d'un pas (module 2.9), sans toucher à son trig Sample
    // ou Lock. Renvoie l'état après coup.
    bool toggleRecordTrig (model::Project& project, PatternRef ref, int track, int step);
    bool hasRecordTrig (const model::Project& project, PatternRef ref, int track, int step);

    // Change la sorte d'un trig existant (2d) : Sample, Lock ou Trigless. Un trig Lock sans p-lock
    // n'existe pas (le trig serait effacé : refusé). Le one-shot ne reste que sur un trig Sample.
    // false : pas sans trig, ou rien à changer.
    bool setStepTrigType (model::Project& project, PatternRef ref, int track, int step, model::TrigType type);

    // One-shot (2d) du trig Sample (record : du trig d'enregistrement). false : le pas n'a pas ce trig,
    // ou rien à changer.
    bool setStepOneShot (model::Project& project, PatternRef ref, int track, int step, bool record, bool once);

    // true si quelque chose a changé. Condition invalide : aucune ; micro-timing borné.
    bool setStepCondition (model::Project& project, PatternRef ref, int track, int step, model::TrigCondition condition);
    bool setStepMicroTiming (model::Project& project, PatternRef ref, int track, int step, int microTiming);

    // Slide d'un pas à trig. false : pas sans trig, ou rien à changer.
    bool setStepSlide (model::Project& project, PatternRef ref, int track, int step, bool slide);

    // Condition suivante (delta > 0) ou précédente dans la liste de l'UI (model::conditionChoice),
    // bornée aux deux bouts.
    model::TrigCondition stepConditionChoice (model::TrigCondition current, int delta) noexcept;

    // Textes de l'écran (ASCII) : "COND 1:2", "COND -" ; "UTIME +3/24", "UTIME 0".
    std::string formatCondition (model::TrigCondition condition);
    std::string formatMicroTiming (int microTiming);
}
