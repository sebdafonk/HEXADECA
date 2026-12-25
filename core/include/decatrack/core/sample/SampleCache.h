#pragma once

#include "SampleData.h"
#include "../Constants.h"

#include <cstddef>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>

namespace decatrack::sample
{
    // Cache des samples Flex, partagé entre les slots, les pistes et les instances du plugin.
    //
    // - Déduplication : un même fichier (chemin canonique, même taille et même date) n'est décodé
    //   qu'une fois ; les demandes suivantes reçoivent le même SampleData. Deux chargements
    //   simultanés du même fichier attendent le même décodage.
    // - Comptage de références : le cache ne garde qu'une référence faible. Le sample est libéré
    //   quand le dernier détenteur (tableau de slots) le lâche, sur le thread qui le lâche (jamais
    //   le thread audio : voir SampleManager).
    // - Budget RAM : un chargement qui dépasserait le budget est refusé avec un message.
    //
    // Thread-safe (verrou interne), mais à n'appeler QUE hors du thread audio.
    class SampleCache
    {
    public:
        explicit SampleCache (std::size_t budgetBytes = kDefaultFlexBudgetBytes);
        ~SampleCache();

        SampleCache (const SampleCache&) = delete;
        SampleCache& operator= (const SampleCache&) = delete;

        // Cache commun à toutes les instances du processus (créé au premier appel, détruit
        // quand plus aucune instance ne le tient).
        static std::shared_ptr<SampleCache> shared();

        struct LoadResult
        {
            std::shared_ptr<const SampleData> sample; // nullptr en cas d'échec
            std::string error;
            bool fromCache = false;                   // vrai si aucun décodage n'a été nécessaire
        };

        // Bloquant (lit et décode le fichier) : thread de chargement uniquement.
        LoadResult load (const std::filesystem::path& file);

        void setBudgetBytes (std::size_t budgetBytes);
        std::size_t budgetBytes() const;

        // RAM des samples vivants, plus celle réservée par les décodages en cours.
        std::size_t bytesInUse() const;

        // Nombre de fichiers différents actuellement en mémoire.
        std::size_t numLoaded() const;

        // Nombre total de décodages effectués (pour les tests de déduplication).
        std::size_t numDecodes() const;

        // Tests : appelé sur le thread de chargement au début de chaque décodage.
        void setDecodeHook (std::function<void (const std::filesystem::path&)> hook);

        // Clé de déduplication d'un chemin (canonique ; insensible à la casse sous Windows).
        static std::wstring keyFor (const std::filesystem::path& file);

    private:
        struct State;
        std::shared_ptr<State> state; // partagé avec les suppresseurs des samples
    };
}
