#pragma once

#include "../model/Project.h"

#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

// Import d'un projet externe (dossier avec project.work et bankNN.work) en projet DecaTrack.
// Lecture seule : aucun fichier d'origine n'est modifié. Jamais sur le thread audio (dans le plugin :
// un thread à part, ui/src/ImportOverlay ; ou outil hors ligne).
namespace decatrack::external
{
    enum class ImportStage
    {
        Project, // project.work et markers
        Locate,  // emplacement des fichiers, recherche dans les dossiers de samples
        Samples, // en-tête de chaque fichier, réglages des slots
        Banks,   // lecture des bankNN.work
        Convert, // parts et patterns
    };

    struct ImportProgress
    {
        ImportStage stage = ImportStage::Project;
        int done = 0;          // éléments faits de l'étape ; Locate : fichiers examinés
        int total = 0;         // 0 : inconnu
        float fraction = 0.0f; // avancement de tout l'import, 0..1, jamais en recul
    };

    struct ImportOptions
    {
        // Réservoir AUDIO du Set, ou dossier du Set qui le contient ;
        // vide : <dossier du projet>/../AUDIO.
        std::filesystem::path audioFolder;

        // Projet en mode « Octatrack behaviour » : l'importé y reste (piste 8 master sur T8, pistes
        // T9 à T16 en machine MIDI).
        bool octatrack = false;

        // Dossiers de samples de l'utilisateur : ce qui manque au Set y est cherché par son nom,
        // dans l'ordre. À faire ici : tempo, trim et slices demandent le fichier.
        std::vector<std::filesystem::path> sampleFolders;

        // Emplacements déjà trouvés lors d'un import précédent du même Set (ImportResult::locatedSamples) :
        // chemin tel que noté dans le Set -> fichier. Un fichier toujours là n'est pas recherché de nouveau.
        std::vector<std::pair<std::string, std::filesystem::path>> knownSamples;

        // Suivi, appelé sur le thread de l'import ; false : abandonner (ImportError::Cancelled).
        std::function<bool (const ImportProgress&)> progress;
    };

    // Ce qui a été repris, ce qui manque et ce qui ne l'est pas. Textes en UTF-8, en français.
    struct ImportReport
    {
        int patterns = 0;    // patterns avec des trigs
        int trigs = 0;
        int lockTrigs = 0;   // trigless locks repris en trigs Lock
        int triglessTrigs = 0; // trigless trigs (codage supposé)
        int oneShotTrigs = 0;  // pas avec un trig one-shot, de lecture (codage supposé) ou d'enregistrement
        int sampleLocks = 0;
        int pitchLocks = 0;
        int rateLocks = 0;
        int sliceLocks = 0;
        int balanceLocks = 0;
        int reverbLocks = 0;
        int ampLocks = 0;    // attaque, HOLD, release et volume
        int delayLocks = 0;
        int conditions = 0;   // trigs avec une condition
        int microTimings = 0; // trigs décalés
        int trigCounts = 0;   // trigs répétés (TRIG COUNT)
        int recordTrigs = 0; // pas avec un trig d'enregistrement
        int samples = 0;     // slots remplis
        int slicedSamples = 0; // dont avec des slices
        std::vector<std::string> missingSamples; // fichiers introuvables (slot gardé avec son chemin)
        std::map<std::string, int> ignored;      // élément non repris -> nombre
        std::vector<std::string> notes;

        void ignore (const std::string& what, int count = 1)
        {
            if (count > 0)
                ignored[what] += count;
        }

        std::string text() const;
    };

    enum class ImportError
    {
        None,
        NoProject,   // project.work absent ou d'un autre format
        NoBank,      // aucun bank lisible
        Cancelled,   // ImportOptions::progress a renvoyé false
    };

    struct ImportResult
    {
        ImportError error = ImportError::None;
        model::Project project;
        ImportReport report;
        std::vector<std::pair<std::string, std::filesystem::path>> locatedSamples; // chemin du Set -> fichier trouvé

        bool ok() const noexcept { return error == ImportError::None; }
    };

    ImportResult importProject (const std::filesystem::path& projectFolder, const ImportOptions& options = {});
}
