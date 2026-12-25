#pragma once

#include "Project.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <string_view>
#include <utility>

namespace decatrack::model
{
    // Projet courant et historique d'undo / redo. Thread message seulement.
    //
    // Chaque modification passe par perform() : l'historique garde l'état d'avant. Grâce au
    // copy-on-write des patterns et des parts, un état gardé ne coûte que les patterns modifiés.
    //
    // Publication vers l'audio : après chaque changement (revision() a augmenté),
    //   exchange.publish (std::make_unique<Project> (history.current()));
    // avec un rt::SnapshotExchange<Project>.
    class ProjectHistory
    {
    public:
        explicit ProjectHistory (Project initial = {}, std::size_t maxUndoSteps = 200);

        const Project& current() const noexcept { return state; }

        // Applique edit (Project&) à une copie du projet courant. Si le projet a changé, l'état
        // précédent part dans l'historique d'undo et le redo est vidé. Renvoie true si changement.
        //
        // mergeId != 0 : les appels successifs avec le même mergeId (un geste d'encodeur, un
        // glisser de souris) ne forment qu'une seule étape d'undo. undo, redo, reset, ou un autre
        // mergeId terminent le regroupement.
        template <typename EditFn>
        bool perform (std::string_view label, EditFn&& edit, std::uint64_t mergeId = 0)
        {
            Project next = state;
            std::forward<EditFn> (edit) (next);
            return commit (std::move (next), label, mergeId);
        }

        bool canUndo() const noexcept { return ! undoStack.empty(); }
        bool canRedo() const noexcept { return ! redoStack.empty(); }

        bool undo();
        bool redo();

        // Change le pattern joué / la chaîne (module 2.8) sans étape d'undo : undo et redo gardent la
        // sélection courante. Renvoie true si changement.
        bool setSelection (const PatternSelection& selection);

        // Nom du projet (celui de son fichier, module 2.12) : hors de l'undo, comme la sélection.
        // Renvoie true si changement.
        bool setName (const std::string& name);

        // Réglages de jeu du crossfader (module 2.7), hors de l'undo comme la sélection. La position
        // n'est pas publiée vers l'audio (elle passe par le moteur) : elle ne change pas revision().
        void setCrossfader (float position) noexcept { state.setCrossfader (position); }
        bool setSceneMute (int side, bool muted) noexcept;

        // Libellé de l'étape qu'undo / redo annulerait (vide s'il n'y en a pas).
        std::string_view undoLabel() const noexcept;
        std::string_view redoLabel() const noexcept;

        std::size_t undoSize() const noexcept { return undoStack.size(); }
        std::size_t redoSize() const noexcept { return redoStack.size(); }

        // Remplace le projet (chargement d'un fichier, nouveau projet) et vide l'historique.
        void reset (Project project);

        // Augmente à chaque changement de current() (perform, undo, redo, reset).
        std::uint64_t revision() const noexcept { return revisionCounter; }

    private:
        struct Entry
        {
            Project project;
            std::string label;
        };

        bool commit (Project next, std::string_view label, std::uint64_t mergeId);

        Project state;
        std::deque<Entry> undoStack; // le plus récent à la fin
        std::deque<Entry> redoStack; // le plus récent à la fin
        std::size_t maxUndo;
        std::uint64_t openMergeId = 0;
        std::uint64_t revisionCounter = 0;
    };
}
