// Captures du navigateur de samples, sur la grille et sur la façade : dossier du kit de démo, un fichier
// choisi et en cours de pré-écoute.
#pragma once

#include "Bench.h"
#include "UserSettings.h"
#include "hardware/HardwareGeometry.h"

namespace
{
    inline void runBrowser (Bench& b, bool hardware)
    {
        auto& settings = b.processor.getSettings();
        const auto previous = settings.lastFolder (UserSettings::Chooser::Browser, juce::File());
        // Un dossier au chemin neutre : la capture ne montre pas le nom d'utilisateur.
        const auto demo = juce::File::getSpecialLocation (juce::File::commonDocumentsDirectory).getChildFile ("Demo samples");
        const bool created = ! demo.exists();

        if (created)
            juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("DecaTrack-demo-kit").copyDirectoryTo (demo);

        settings.setLastFolder (UserSettings::Chooser::Browser, demo);

        namespace hw = decatrack::ui::hw; // LOAD, sur l'écran
        b.click (juce::Point<float> (hw::kGraph.getRight() - 87.0f, hw::kGraph.getY() + 6.0f));
        pump (400);

        for (int i = 0; i < 3; ++i) // « .. » puis deux fichiers
            b.key (juce::KeyPress::downKey);

        juce::AudioBuffer<float> audio (b.processor.getTotalNumOutputChannels(), 512);
        juce::MidiBuffer midi;
        pump (400);

        for (int i = 0; i < 8; ++i) // la tête de lecture avance un peu
        {
            audio.clear();
            midi.clear();
            b.processor.processBlock (audio, midi);
        }

        b.shot (hardware ? "facade-19-browser" : "33-navigateur", 2300);
        b.key (juce::KeyPress::returnKey); // chargé sur la piste choisie
        b.shot (hardware ? "facade-20-charge" : "28b-charge", 100);
        b.key (juce::KeyPress::escapeKey);
        b.shot (hardware ? "facade-21-ferme" : "28c-ferme", 300);

        settings.setLastFolder (UserSettings::Chooser::Browser, previous);

        if (created)
            demo.deleteRecursively();
    }
}
