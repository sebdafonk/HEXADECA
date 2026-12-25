#pragma once

#include <juce_data_structures/juce_data_structures.h>

#include <utility>
#include <vector>

namespace decatrack
{
    // Les derniers Sets externes importés (menu du projet > Open recent), dans DecaTrack-recent.settings,
    // communs à toutes les instances. Pour chacun : son dossier, le dossier AUDIO choisi et où ses samples
    // ont été trouvés, pour ne pas les chercher de nouveau.
    class RecentImports
    {
    public:
        static constexpr int kMaxEntries = 10;

        struct Entry
        {
            juce::File folder;
            juce::File audioFolder; // vide : celui à côté du projet
            std::vector<std::pair<juce::String, juce::String>> samples; // chemin noté dans le Set -> fichier trouvé
        };

        RecentImports();

        std::vector<Entry> entries(); // le plus récent d'abord
        void add (const Entry& entry); // en tête ; un même dossier n'est gardé qu'une fois
        void clear();

    private:
        void store (const std::vector<Entry>& list);

        juce::PropertiesFile file;
    };
}
