#pragma once

#include "../model/ProjectFile.h"
#include "../model/ProjectHistory.h"
#include "../rt/SnapshotExchange.h"
#include "../sample/SampleManager.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace decatrack::session
{
    // Projet en cours d'édition côté thread message (module 1.5) : historique d'undo, publication
    // vers l'audio et chargement des samples.
    //
    // Chaque changement du projet (perform, undo, redo, reset, load) :
    //   - publie une copie du projet dans le SnapshotExchange lu par le moteur (sans verrou côté audio) ;
    //   - met le SampleManager en accord avec la liste des samples du projet (model::SampleList) :
    //     un slot dont le fichier a changé est chargé, un slot vidé est déchargé (non bloquant).
    //
    // Un seul thread à la fois (celui qui écrit dans le SnapshotExchange) ; le plugin la protège par
    // un verrou, car l'hôte peut demander l'état depuis un autre thread que l'UI. Jamais l'audio.
    class ProjectSession
    {
    public:
        // Publie initial et lance le chargement de ses samples.
        ProjectSession (rt::SnapshotExchange<model::Project>& exchange, sample::SampleManager& samples,
                        model::Project initial = {});

        const model::Project& current() const noexcept { return history.current(); }
        std::uint64_t revision() const noexcept { return history.revision(); }
        const model::ProjectHistory& getHistory() const noexcept { return history; }

        // Voir ProjectHistory::perform (mergeId : un geste = une étape d'undo). Publie si changement.
        template <typename EditFn>
        bool perform (std::string_view label, EditFn&& edit, std::uint64_t mergeId = 0)
        {
            if (! history.perform (label, std::forward<EditFn> (edit), mergeId))
                return false;

            publish();
            return true;
        }

        bool undo();
        bool redo();

        // Pattern joué ou chaîne (module 2.8) : sans étape d'undo, publié vers l'audio, qui attend la
        // fin du pattern en cours. true si changement.
        bool select (const model::PatternSelection& selection);

        // Pré-écoute (presets, kits) : publie other à la place du projet, sans toucher à l'historique, et
        // charge ses samples. endAudition, ou tout changement du projet, revient au projet.
        void audition (const model::Project& other);
        void endAudition();

        // Crossfader (module 2.7), hors de l'undo. La position est seulement gardée pour la
        // sauvegarde (à donner avant save / saveFile) ; la coupure d'un côté est publiée à l'audio.
        void setCrossfader (float position) noexcept { history.setCrossfader (position); }
        bool setSceneMute (int side, bool muted);

        // Nouveau projet : remplace le projet, vide l'historique, sans fichier ni modification.
        void reset (model::Project project);

        // Projet converti depuis un autre format : comme reset, mais à enregistrer.
        void adopt (model::Project project);

        // État complet (projet, liste des samples, fichier relié), pour l'hôte.
        std::vector<std::uint8_t> save() const;

        // Charge un état écrit par save(). En cas d'erreur, le projet courant est gardé.
        model::LoadError load (std::span<const std::uint8_t> bytes);

        // ---- Fichiers de projet (module 2.12, ProjectFiles.cpp) ----
        const std::string& projectFile() const noexcept { return file; } // UTF-8, vide : aucun

        // Vrai s'il y a des modifications qu'un nouveau projet ou une ouverture perdrait (le nom et
        // le pattern choisi ne comptent pas ; une chaîne compte).
        bool modified() const;

        // Ouvre un fichier : le projet prend son nom. En cas d'erreur, le projet courant est gardé.
        model::LoadError openFile (const std::filesystem::path& path);

        // Enregistre dans un fichier, qui devient celui du projet. false : écriture impossible.
        bool saveFile (const std::filesystem::path& path);

        // Redemande les samples dont le chargement a échoué (fichier revenu). Renvoie leur nombre.
        int retryFailedSamples();

        // Détruit les projets que l'audio a rendus (à appeler régulièrement, ex. timer de l'UI).
        std::size_t collectGarbage() { return exchange.collectGarbage(); }

    private:
        void publish();
        void syncSamples (const model::Project& project);
        void replace (model::Project project, std::string newFile, bool unsaved);
        int forgetFailedSamples(); // ils seront redemandés au prochain syncSamples

        rt::SnapshotExchange<model::Project>& exchange;
        sample::SampleManager& samples;
        model::ProjectHistory history;

        bool auditioning = false;                // une pré-écoute est publiée à la place du projet
        std::string file;                        // fichier du projet, UTF-8
        std::optional<model::Project> savedState; // projet enregistré ou neuf ; vide : à enregistrer

        // Fichier demandé au SampleManager pour chaque slot (dernière demande envoyée).
        std::array<std::string, kNumFlexSlots> requestedFlex {};
        std::array<std::string, kNumStaticSlots> requestedStatic {};
    };
}
