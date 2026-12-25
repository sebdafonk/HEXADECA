#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

// Navigateur de samples : contenu d'un dossier et détails d'un fichier. Jamais sur le thread audio.
namespace decatrack::session
{
    struct BrowserEntry
    {
        std::filesystem::path path;
        std::string name; // UTF-8
        bool folder = false;
    };

    bool isBrowsableAudioFile (const std::filesystem::path& file); // WAV, AIFF, REX2

    // Sous-dossiers puis fichiers audio, triés par nom (sans la casse, les nombres par valeur : 2 avant 10).
    // Les éléments cachés (nom en « . ») sont laissés ; dossier illisible : liste vide.
    std::vector<BrowserEntry> listFolder (const std::filesystem::path& folder);

    struct FileDetails
    {
        double seconds = 0.0;
        double sampleRate = 0.0;
        int channels = 0;
    };

    // Lu dans l'en-tête ; vide : illisible, ou REX2 (dont l'en-tête ne suffit pas).
    std::optional<FileDetails> readFileDetails (const std::filesystem::path& file);
}
