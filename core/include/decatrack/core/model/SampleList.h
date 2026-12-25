#pragma once

#include "../Constants.h"
#include "SampleSetup.h"

#include <array>
#include <string>

namespace decatrack::model
{
    // Liste des samples du projet (module 1.5) : le fichier de chaque slot Flex et Static.
    // Les pistes désignent un slot (TrackSound::sampleSlot) ; le fichier, lui, est rangé ici.
    // Chemins en UTF-8, tels que l'utilisateur les a choisis (vide : slot libre).
    //
    // Le moteur du plugin charge dans le SampleManager ce que décrit la liste (session::ProjectSession) :
    // changer un chemin ici, puis publier le projet, suffit à charger ou décharger un slot.
    struct SampleList
    {
        std::array<std::string, kNumFlexSlots> flex {};
        std::array<std::string, kNumStaticSlots> statics {};

        // Réglages de chaque slot (module 2.3) : slices, tempo d'origine.
        // Les derniers : ceux des recorders (module 2.9), qui n'ont pas de fichier.
        std::array<SampleSetup, kNumFlexSlots + kNumRecorderSlots> flexSetup {};
        std::array<SampleSetup, kNumStaticSlots> staticSetup {};

        bool operator== (const SampleList&) const = default;
    };

    constexpr bool isValidFlexSlot (int slot) noexcept { return slot >= 0 && slot < kNumFlexSlots; }
    // Slot qu'une machine Flex peut jouer : un fichier, ou un recorder (module 2.9).
    constexpr bool isPlayableFlexSlot (int slot) noexcept { return isValidFlexSlot (slot) || isRecorderSlot (slot); }
    constexpr bool isValidStaticSlot (int slot) noexcept { return slot >= 0 && slot < kNumStaticSlots; }
}
