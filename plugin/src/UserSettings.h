#pragma once

#include <juce_data_structures/juce_data_structures.h>

namespace decatrack
{
    // Réglages de la machine, communs à toutes les instances (VST3 et standalone) et indépendants du
    // projet, dans DecaTrack-user.settings : largeur de la fenêtre, dossiers où chercher les samples,
    // derniers dossiers choisis dans les sélecteurs.
    // Le fichier est relu avant chaque accès : une autre instance a pu le changer.
    class UserSettings
    {
    public:
        UserSettings();

        int editorWidth();                 // 0 : jamais mémorisée
        void setEditorWidth (int width);

        juce::StringArray sampleFolders(); // chemins complets, sous-dossiers compris à la recherche
        void addSampleFolder (const juce::String& folder);
        void removeSampleFolder (const juce::String& folder);

        enum class Chooser { ImportProject, ImportAudio, SampleFolder, Browser, Export };

        // Point de départ d'un sélecteur de dossier : le dernier choisi, sinon fallback.
        juce::File lastFolder (Chooser chooser, const juce::File& fallback);
        void setLastFolder (Chooser chooser, const juce::File& folder);

        // Bibliothèque de presets et de kits ; par défaut Documents/HEXADECA/Library.
        juce::File presetLibrary();
        void setPresetLibrary (const juce::File& folder);

        // Pré-écoute du navigateur de samples : niveau (dB), sortie Cue, lecture au clic.
        float previewLevel();
        void setPreviewLevel (float db);
        bool previewCue();
        void setPreviewCue (bool cue);
        bool previewAuto();
        void setPreviewAuto (bool play);
        // Métronome et pré-compte (0..2 mesures) de l'horloge interne.
        bool fire();                 // Akai Fire (version autonome)
        void setFire (bool on);
        bool slMk3();                // Novation SL MkIII (version autonome)
        void setSlMk3 (bool on);
        bool metronome();
        void setMetronome (bool enabled);
        int countInBars();
        void setCountInBars (int bars);
        int keyboardChannel(); // clavier MIDI : render::KeyboardSetup::channel
        void setKeyboardChannel (int channel);
        int autoChannel(); // canal de la piste choisie, 0 : coupé ; par défaut le premier après les pistes
        void setAutoChannel (int channel);
        bool recordQuantize(); // enregistrement des notes au pas le plus proche (défaut)
        void setRecordQuantize (bool quantize);
        // La fenêtre s'ouvre sur la façade ; true : sur la grille (outil de captures, jamais l'interface).
        bool startOnGrid();
        void setStartOnGrid (bool grid);
        // Menu SKIN : « aarrggbb », commune aux deux vues. Jamais choisie : ambre.
        juce::String accentColour();
        void setAccentColour (const juce::String& argb);
        bool lightMetal(); // menu SKIN : aluminium clair, textes noirs (sombre au départ)
        void setLightMetal (bool light);

    private:
        void write (const char* key, const juce::var& value);

        juce::PropertiesFile file;
    };
}
