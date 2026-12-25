#pragma once

#include "PatternEditing.h"

namespace decatrack::session
{
    // Slots de samples du projet : kNumFlexSlots Flex et kNumStaticSlots Static, numérotés à partir
    // de 0. Une piste Static lit la liste Static, les autres la liste Flex (streamed = false).
    // Fonctions pures sur un Project, à appeler dans ProjectSession::perform (thread message).

    const std::string& slotFile (const model::Project& project, bool streamed, int slot) noexcept;
    void setSlotFile (model::Project& project, bool streamed, int slot, std::string file);

    // Vrai si une part (ou sa copie mémorisée) ou un verrou de sample désigne ce slot.
    bool sampleSlotReferenced (const model::Project& project, bool streamed, int slot);

    // Liste lue par la piste, et son slot dans la part du pattern (-1 : aucun).
    bool usesStaticList (const model::Project& project, PatternRef ref, int track);
    int trackSlot (const model::Project& project, PatternRef ref, int track);

    // Slot joué par un pas : son verrou de sample, sinon celui de la part (step < 0 : la part).
    int stepSlot (const model::Project& project, PatternRef ref, int track, int step);

    // Comme assignFlexSample, dans la liste de la machine de la piste (Static, sinon Flex).
    int assignSample (model::Project& project, PatternRef ref, int track, const std::string& file);

    // Choisit le slot de la piste dans la part. Une machine sans sample repasse en Flex.
    bool setTrackSlot (model::Project& project, PatternRef ref, int track, int slot);

    // Verrouille le sample d'un pas : le pas reçoit un trig Sample s'il n'en a pas. Le slot de la
    // part enlève le verrou.
    bool setSampleLock (model::Project& project, PatternRef ref, int track, int step, int slot);
}
