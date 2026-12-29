#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "SetExportJob.h"
#include "hardware/HardwareView.h"

#include <decatrack/core/session/PatternEditing.h>

// Export du Set (mode « Octatrack behaviour ») : choix du dossier et lancement. Le rapport s'affiche
// sur l'écran de la façade (hardware/HardwareExport.cpp).
namespace decatrack
{
    void DecaTrackEditor::chooseSetExportFolder()
    {
        chooser = std::make_unique<juce::FileChooser> (
            "Export folder (a Set folder is created inside)",
            processor.getSettings().lastFolder (UserSettings::Chooser::Export,
                                                juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)));
        juce::Component::SafePointer<DecaTrackEditor> safe (this);

        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [safe] (const juce::FileChooser& fc)
        {
            if (safe == nullptr || fc.getResult() == juce::File())
                return;

            safe->processor.getSettings().setLastFolder (UserSettings::Chooser::Export, fc.getResult());
            safe->startSetExport (fc.getResult());
        });
    }

    void DecaTrackEditor::startSetExport (const juce::File& parent)
    {
        // Réglages de la machine hôte : le projet ne les porte pas, les fichiers du Set non plus.
        std::vector<std::string> alsoLeft;
        auto& remote = processor.getMidiRemote();
        bool learned = false;

        for (int target = 0; target < control::kNumMidiTargets; ++target)
            learned = learned || remote.controlOf (target).has_value();

        for (int key = 0; key < control::kNumRecTargets; ++key)
            learned = learned || remote.recNoteOf (key).has_value();

        if (learned)
            alsoLeft.emplace_back ("MIDI learn assignments");

        if (processor.keyboardChannel() != 0)
            alsoLeft.emplace_back ("KEYS setting (MIDI keyboard)");

        setExport.reset(); // un export précédent encore affiché
        setExport = std::make_unique<ui::SetExportJob> (processor.getEngine().project(),
                                                        session::pathFromUtf8 (parent.getFullPathName().toStdString()),
                                                        std::move (alsoLeft), [this]
        {
            if (hardwareView != nullptr)
                hardwareView->repaint();
        });
        hardwareView->showSetExport();
    }

    void DecaTrackEditor::closeSetExport()
    {
        setExport.reset(); // en cours : abandonné
        hardwareView->repaint();
    }
}
