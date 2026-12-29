#include "PluginEditor.h"
#include "ImportOverlay.h"
#include "PluginProcessor.h"
#include "RecentImports.h"

#include <decatrack/core/external/MissingSamples.h>
#include <decatrack/core/external/SetImport.h>
#include <decatrack/core/session/PatternEditing.h>

// Menu du projet > Import external Set project : dossier du projet, dossier AUDIO du Set (demandé seulement
// s'il n'est pas à côté), conversion (core/external) sous une barre de progression, puis rapport.
namespace decatrack
{
    namespace
    {
        juce::String utf8 (const std::string& text) { return juce::String::fromUTF8 (text.data(), (int) text.size()); }
        juce::String utf8 (const char* text) { return juce::String (juce::CharPointer_UTF8 (text)); }

        std::filesystem::path toPath (const juce::File& file)
        {
            return file == juce::File() ? std::filesystem::path()
                                        : session::pathFromUtf8 (file.getFullPathName().toStdString());
        }

        constexpr auto kChooseFolder = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories;
    }

    void DecaTrackEditor::chooseSetToImport()
    {
        chooser = std::make_unique<juce::FileChooser> (utf8 ("Project folder to import (with project.work)"),
                                                       processor.getSettings().lastFolder (
                                                           UserSettings::Chooser::ImportProject,
                                                           juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)));
        juce::Component::SafePointer<DecaTrackEditor> safe (this);

        chooser->launchAsync (kChooseFolder, [safe] (const juce::FileChooser& fc)
        {
            const auto folder = fc.getResult();

            if (safe == nullptr || folder == juce::File())
                return;

            // La prochaine fois, on repart du dossier qui contient les projets.
            safe->processor.getSettings().setLastFolder (UserSettings::Chooser::ImportProject, folder.getParentDirectory());

            if (folder.getSiblingFile ("AUDIO").isDirectory() || ! safe->processor.sampleFolders().isEmpty())
            {
                safe->importSet (folder, {});
                return;
            }

            // Projet copié hors de son Set : on demande où sont les samples (annuler : sans eux).
            safe->chooser = std::make_unique<juce::FileChooser> (
                "Set AUDIO folder (Cancel: import without it)",
                safe->processor.getSettings().lastFolder (UserSettings::Chooser::ImportAudio, folder.getParentDirectory()));
            safe->chooser->launchAsync (kChooseFolder, [safe, folder] (const juce::FileChooser& audio)
            {
                if (safe == nullptr)
                    return;

                if (audio.getResult() != juce::File())
                    safe->processor.getSettings().setLastFolder (UserSettings::Chooser::ImportAudio, audio.getResult());

                safe->importSet (folder, audio.getResult());
            });
        });
    }

    void DecaTrackEditor::importSet (const juce::File& projectFolder, const juce::File& audioFolder,
                                     std::vector<std::pair<std::string, std::filesystem::path>> known)
    {
        external::ImportOptions options;
        options.audioFolder = toPath (audioFolder);
        options.knownSamples = std::move (known);
        options.octatrack = project.octatrack; // le projet importé garde le mode

        for (const auto& folder : processor.sampleFolders())
            options.sampleFolders.push_back (session::pathFromUtf8 (folder.toStdString()));

        // Le voile est détruit avec l'éditeur : « this » vaut tant que ses fonctions sont appelées.
        const auto report = std::make_shared<std::pair<juce::String, juce::String>>(); // titre, rapport
        ui::ImportOverlay::Callbacks callbacks;

        callbacks.converted = [this, report, projectFolder, audioFolder] (external::ImportResult&& result)
        {
            std::vector<ui::ImportOverlay::Slot> wanted;

            if (! result.ok())
            {
                showMessage (result.error == external::ImportError::NoProject ? "No project.work in this folder"
                                                                              : "No readable bank in this folder");
                return wanted;
            }

            for (int slot = 0; slot < kNumFlexSlots; ++slot)
                if (! result.project.flexSample (slot).empty())
                    wanted.push_back ({ sample::SlotKind::Flex, slot });

            for (int slot = 0; slot < kNumStaticSlots; ++slot)
                if (! result.project.staticSample (slot).empty())
                    wanted.push_back ({ sample::SlotKind::Static, slot });

            *report = { utf8 (result.project.name), utf8 (result.report.text()) };

            // Open recent : le dossier, l'AUDIO choisi et où chaque sample a été trouvé.
            RecentImports::Entry recent;
            recent.folder = projectFolder;
            recent.audioFolder = audioFolder;

            for (const auto& [stored, found] : result.locatedSamples)
                recent.samples.emplace_back (utf8 (stored), utf8 (session::utf8FromPath (found)));

            RecentImports().add (recent);

            // Journal des samples introuvables, complété à chaque import.
            const auto log = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                                 .getChildFile ("HEXADECA").getChildFile ("Missing samples.txt");
            const bool logged = external::appendMissingSamples (
                toPath (log), result.report, toPath (projectFolder),
                juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H:%M").toStdString());

            if (! result.report.missingSamples.empty())
                report->second += (logged ? "\nFull list added to " : "\nCould not write ") + log.getFullPathName();
            processor.adoptProject (std::move (result.project));
            projectReplaced (utf8 ("IMPORTED ") + report->first);
            return wanted;
        };

        callbacks.state = [this] (ui::ImportOverlay::Slot s) { return processor.getEngine().sampleState (s.kind, s.slot); };

        callbacks.finished = [this, report]
        {
            importOverlay.reset();

            if (report->second.isNotEmpty())
                showImportReport (report->first, report->second);
        };

        importOverlay = std::make_unique<ui::ImportOverlay> (projectFolder.getFileName(), toPath (projectFolder),
                                                             std::move (options), std::move (callbacks));
        addAndMakeVisible (*importOverlay);
        importOverlay->setBounds (getLocalBounds());
    }

    void DecaTrackEditor::showImportReport (const juce::String& title, const juce::String& report)
    {
        const auto options = juce::MessageBoxOptions()
                                 .withIconType (juce::MessageBoxIconType::InfoIcon)
                                 .withTitle ("Import : " + title)
                                 .withMessage (report)
                                 .withButton ("Copy", 1)
                                 .withButton ("Close", 0)
                                 .withAssociatedComponent (this);

        juce::AlertWindow::showAsync (options, [report] (int result)
        {
            if (result == 1)
                juce::SystemClipboard::copyTextToClipboard (report);
        });
    }
}
