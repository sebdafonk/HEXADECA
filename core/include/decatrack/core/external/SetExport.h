#pragma once

#include "../model/Project.h"

#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <vector>

// Export d'un projet en mode « Octatrack behaviour » en un Set pour la machine (lot 2) :
//   <Set>/AUDIO/            samples (.wav ou .aif, 44,1 kHz 16 ou 24 bits) et leurs .ot
//   <Set>/<Projet>/         project, markers, bank01..16, arr01..08, en .work et .strd
// Refusé hors du mode, ou tant qu'une piste n'est pas conforme. Le projet n'est pas modifié.
// Jamais sur le thread audio (dans le plugin : un thread à part).
namespace decatrack::external
{
    enum class SetExportError
    {
        None,
        NotOctaMode,  // le projet n'est pas en mode
        NotCompliant, // des pistes ne respectent pas la répartition (session::octaViolations)
        CannotCreate, // dossier impossible à créer
        WriteFailed,  // un fichier n'a pas pu être écrit
        Cancelled,
    };

    struct SetExportProgress
    {
        int done = 0;  // étapes faites : samples, puis banks, puis le reste
        int total = 0;
    };

    struct SetExportOptions
    {
        // Réglages de la machine hôte que le projet ne porte pas (MIDI learn, KEYS) : ajoutés à « left behind ».
        std::vector<std::string> alsoLeft;

        // Suivi, appelé sur le thread de l'export ; false : abandonner.
        std::function<bool (const SetExportProgress&)> progress;
    };

    // Ce qui est écrit, approché ou laissé. Textes affichés : en anglais.
    struct SetExportReport
    {
        bool os140 = false; // format 1.40 (tempo par pattern), sinon 1.30D
        int samples = 0;    // fichiers audio dans AUDIO
        int converted = 0;  // dont convertis (fréquence, résolution ou format)
        int banks = 0;      // banks avec des trigs
        int patterns = 0;   // patterns avec des trigs
        int trigs = 0;      // trigs des pistes audio
        int midiTrigs = 0;  // trigs des pistes MIDI
        int parts = 0;      // parts jouées par ces patterns
        int scenes = 0;     // scènes réglées
        std::vector<std::string> missingSamples; // fichiers introuvables (UTF-8)
        std::vector<std::string> failedSamples;  // fichiers illisibles ou non copiés (UTF-8)
        std::map<std::string, int> approximated; // élément approché -> nombre
        std::map<std::string, int> left;         // élément non écrit -> nombre
        std::vector<std::string> notes;

        void approximate (const std::string& what, int count = 1)
        {
            if (count > 0)
                approximated[what] += count;
        }

        void leave (const std::string& what, int count = 1)
        {
            if (count > 0)
                left[what] += count;
        }

        std::string text() const;
    };

    struct SetExportResult
    {
        SetExportError error = SetExportError::None;
        std::filesystem::path setFolder, projectFolder;
        SetExportReport report;

        bool ok() const noexcept { return error == SetExportError::None; }
    };

    // Nom du dossier du Set et de celui du projet : ASCII, sans caractère interdit, 16 au plus.
    std::string setFolderName (const std::string& projectName);

    // Crée parent/<nom> (« <nom> 2 »... s'il existe et n'est pas vide) et y écrit le Set.
    SetExportResult exportSet (const model::Project& project, const std::filesystem::path& parent,
                               const SetExportOptions& options = {});
}
