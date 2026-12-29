#pragma once

#include "PatternEditing.h"
#include "../model/Preset.h"

#include <string>
#include <vector>

// Passage des presets et kits entre le projet et la bibliothèque ou la réserve. Fonctions sur un
// Project, à appeler dans ProjectSession::perform (thread message ; comparent des fichiers).
namespace decatrack::session
{
    // Le son d'une piste de la part jouée par le pattern ref. Nom vide, sans étiquette (MIDI mise
    // d'office à une machine MIDI).
    model::Preset presetFromTrack (const model::Project& project, PatternRef ref, int track);
    model::Kit kitFromPart (const model::Project& project, int bank, int part);

    // Nom proposé à l'enregistrement : celui du sample en majuscules, sinon « T3 THRU ».
    std::string suggestedPresetName (const model::Project& project, PatternRef ref, int track);

    // Pose le son sur la piste. Son sample va dans un slot qui a déjà ce contenu avec ces réglages,
    // sinon dans un slot libre : aucun slot occupé n'est modifié. false : aucun slot libre (les
    // réglages sont posés, la piste reste sans sample).
    bool applyPreset (model::Project& project, PatternRef ref, int track, const model::Preset& preset);

    // Remplace la part (sons et scènes). false : un sample au moins n'a pas trouvé de slot.
    bool applyKit (model::Project& project, int bank, int part, const model::Kit& kit);

    // Sons que applyKit mettrait dans la part, avant le choix des slots : en mode Octatrack, les
    // pistes vierges du kit suivent le mode (blockedTrack dit ensuite si le kit est refusé).
    model::Part kitContent (const model::Project& project, const model::Kit& kit);

    // Charge le kit dans les parts neuves jouées par des patterns vides (sans aucun trig), jamais
    // dans une part qu'un pattern écrit utilise. Renvoie le nombre de parts chargées.
    int loadKitToEmptyPatterns (model::Project& project, const model::Kit& kit);

    enum class PoolResult { Added, AlreadyThere, Full, MidiRefused };

    PoolResult addToPool (model::Project& project, const model::Preset& preset);

    // Ajoute à la réserve les pistes réglées du kit (« <kit> T1 »). Renvoie le nombre ajouté.
    int addKitToPool (model::Project& project, const model::Kit& kit);

    // Même son : machine, réglages, sample (même contenu) et réglages du sample. Noms ignorés.
    bool sameSound (const model::Preset& a, const model::Preset& b);

    // Vrai si une piste d'une part utilisée par un pattern écrit a ce son.
    bool presetUsed (const model::Project& project, const model::Preset& preset);
    bool kitUsed (const model::Project& project, const model::Kit& kit);

    // Même fichier, ou même contenu octet pour octet.
    bool sameFileContent (const std::string& a, const std::string& b);
}
