#pragma once

#include "../model/Project.h"

#include <cstdint>
#include <filesystem>
#include <string>

namespace decatrack::session
{
    // Éditions du projet faites par l'UI minimale (module 1.5). Fonctions pures sur un Project, à
    // appeler dans ProjectSession::perform (thread message) : rien ici ne touche l'audio.

    // Les touches de pas montrent une page de kStepsPerPage pas ; un pattern de kMaxSteps pas en a
    // kMaxStepPages.
    inline constexpr int kStepsPerPage = 16;
    inline constexpr int kMaxStepPages = (model::kMaxSteps + kStepsPerPage - 1) / kStepsPerPage;

    // Pattern édité (module 2.8 : en lecture, celui que le séquenceur joue ; voir BankEditing).
    struct PatternRef
    {
        int bank = 0;
        int pattern = 0;
    };

    // Nombre de pages d'une longueur (au moins 1) ; page d'un pas.
    constexpr int stepPageCount (int length) noexcept
    {
        return length <= kStepsPerPage ? 1 : (length + kStepsPerPage - 1) / kStepsPerPage;
    }

    constexpr int pageOfStep (int step) noexcept { return step < 0 ? 0 : step / kStepsPerPage; }

    // FUNC + PAGE : une page de plus (longueur arrondie à la page entière suivante), et retour à une
    // seule page après kMaxStepPages.
    constexpr int nextPageLength (int length) noexcept
    {
        const int pages = stepPageCount (length);
        const int next = pages >= kMaxStepPages || length >= model::kMaxSteps ? 1 : pages + 1;
        const int result = next * kStepsPerPage;
        return result < model::kMaxSteps ? result : model::kMaxSteps;
    }

    // Pas joué par une piste pour le tick du séquenceur (Sequencer::currentTick) ; -1 si tick < 0.
    int playingStep (const model::Pattern& pattern, int track, std::int64_t tick) noexcept;

    bool hasTrig (const model::Project& project, PatternRef ref, int track, int step);

    // Pose un trig Sample, ou enlève le trig du pas (et ses p-locks : le pas redevient vide).
    // Renvoie l'état après coup (true : trig posé). Piste ou pas invalide : rien, false.
    bool toggleTrig (model::Project& project, PatternRef ref, int track, int step);

    // Longueur du pattern (bornée à 1..kMaxSteps).
    void setPatternLength (model::Project& project, PatternRef ref, int length);

    // Mute / solo d'une piste (mixeur du projet).
    void toggleTrackMute (model::Project& project, int track);
    void toggleTrackSolo (model::Project& project, int track);

    // Slots de samples (définitions : SlotEditing.cpp ; voir aussi SlotEditing.h).
    // Vrai si un TrackSound d'une part quelconque (toutes banks) ou un verrou de sample désigne ce slot Flex.
    // ignoreBank / ignorePart / ignoreTrack : un emplacement à ne pas compter (-1 : aucun).
    bool flexSlotReferenced (const model::Project& project, int slot,
                             int ignoreBank = -1, int ignorePart = -1, int ignoreTrack = -1);

    // Slot Flex qui contient déjà ce fichier (même chaîne UTF-8), ou -1.
    int findFlexSlot (const model::Project& project, const std::string& file);

    // Charge un fichier sur une piste (machine Flex) dans la part du pattern ref. Choix du slot :
    //   1. un slot qui contient déjà ce fichier ;
    //   2. sinon le slot actuel de la piste, s'il est vide ;
    //   3. sinon le premier slot libre (sans fichier et désigné par personne).
    // Les slots sont la réserve du projet : charger n'en efface aucun. Renvoie le slot, ou -1 (piste
    // invalide, fichier vide, aucun slot libre).
    int assignFlexSample (model::Project& project, PatternRef ref, int track, const std::string& file);

    // Chemins : le projet les garde en UTF-8.
    std::string utf8FromPath (const std::filesystem::path& path);
    std::filesystem::path pathFromUtf8 (const std::string& utf8);
}
