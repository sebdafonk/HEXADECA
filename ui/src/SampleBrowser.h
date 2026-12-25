#pragma once

#include <decatrack/core/session/FileBrowser.h>
#include <juce_core/juce_core.h>

#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

namespace decatrack::ui
{
    // État du navigateur de samples, tenu par l'éditeur : commun à la grille et à la façade.
    // Gestes : EditorBrowser.cpp ; dessin et souris : grid/InspectorBrowser.cpp.
    struct SampleBrowser
    {
        static constexpr int kRows = 10; // lignes visibles des deux listes

        bool open = false;
        int slot = -1;         // cible du chargement : un slot (liste SLOTS), -1 : la piste choisie
        bool streamed = false; // ce slot est un Static
        bool autoPlay = true;  // choisir un fichier le joue

        juce::File folder;
        bool hasParent = false; // la première ligne est « .. »
        std::vector<session::BrowserEntry> entries;
        std::vector<std::optional<juce::String>> details; // colonne de droite, lue à l'affichage
        int selected = -1;
        int scroll = 0;

        std::vector<std::pair<juce::String, juce::File>> places; // dossiers de samples, puis le disque
        int placesScroll = 0;

        std::uint64_t shownVersion = 0; // pré-écoute : ce que l'écran montre
        bool wasPlaying = false;

        juce::File selectedFile() const // vide : rien, ou un dossier
        {
            return selected >= 0 && selected < (int) entries.size() && ! entries[(size_t) selected].folder
                       ? juce::File (juce::String (entries[(size_t) selected].path.wstring().c_str()))
                       : juce::File();
        }
    };
}
