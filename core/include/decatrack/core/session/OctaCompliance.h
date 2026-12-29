#pragma once

#include "PatternEditing.h"

#include <vector>

// Mode « Octatrack behaviour » : pistes qui ne respectent pas la répartition (machine MIDI sur
// T1 à T8, machine audio sur T9 à T16) et refus des actions qui en créeraient une.
namespace decatrack::session
{
    struct OctaViolation
    {
        int bank = 0;
        int part = 0;
        int track = 0;
        model::MachineType machine = model::MachineType::Flex; // celle de la piste, non permise

        bool operator== (const OctaViolation&) const = default;
    };

    // Toutes les pistes non conformes du projet, dans l'ordre bank, part, piste. Vide hors du mode.
    std::vector<OctaViolation> octaViolations (const model::Project& project);

    // Première piste que « incoming », mis à la place de la part, rendrait non conforme : sa machine
    // n'est pas permise et n'est pas celle qu'elle a déjà. -1 : aucune (toujours hors du mode).
    int blockedTrack (const model::Project& project, int bank, int part, const model::Part& incoming) noexcept;

    // La même chose à la place d'une part donnée (les patterns vides d'un kit).
    int blockedTrack (const model::Project& project, const model::Part& current, const model::Part& incoming) noexcept;

    // Message d'un refus sur cette piste (texte affiché : en anglais).
    const char* lockedMessage (int track) noexcept;

    enum class MachineChange
    {
        Changed,
        Unchanged, // déjà cette machine, ou piste ou pattern invalides
        Locked     // refusée par le mode
    };

    // Machine que donne l'encodeur MACH quand on le tourne de current vers wanted : les machines non
    // permises sont sautées (dans l'ordre de MachineType, celui de l'encodeur). Rien de permis dans ce
    // sens : current. Hors du mode : wanted.
    model::MachineType reachableMachine (const model::Project& project, int track, model::MachineType current,
                                         model::MachineType wanted) noexcept;

    // Change la machine d'une piste, dans la part du pattern.
    MachineChange setTrackMachine (model::Project& project, PatternRef ref, int track, model::MachineType machine);
}
