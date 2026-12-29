#include "PluginEditor.h"
#include "PlatformText.h"
#include "PluginProcessor.h"
#include "hardware/HardwareView.h"
#include "RecentImports.h"

#include <decatrack/core/model/ProjectFile.h>
#include <decatrack/core/session/BankEditing.h>
#include <decatrack/core/session/OctaCompliance.h>
#include <decatrack/core/session/PatternEditing.h>
#include <decatrack/core/session/ProjectExport.h>

#include <thread>

// Projets (module 2.12) : menu de l'écran PROJECT, nouveau, ouvrir, enregistrer, samples introuvables,
// et touches SAVE / RELOAD Part.
namespace decatrack
{
    namespace
    {
        enum MenuItem { kNewEmpty = 1, kNewDemo, kOpen, kSave, kSaveAs, kRelink, kImport, kExport, kClearRecent, kOctaMode,
                        kExportSet, kRecentFirst = 100 }; // kRecentFirst + n : le n-ième Set récent

        juce::String utf8 (const char* text) { return juce::String (juce::CharPointer_UTF8 (text)); }

        juce::File toFile (const std::filesystem::path& path)
        {
            const auto text = session::utf8FromPath (path);
            return path.empty() ? juce::File() : juce::File (juce::String::fromUTF8 (text.data(), (int) text.size()));
        }

        std::filesystem::path toPath (const juce::File& file)
        {
            return session::pathFromUtf8 (file.getFullPathName().toStdString());
        }

        juce::String loadErrorText (model::LoadError error)
        {
            switch (error)
            {
                case model::LoadError::NewerVersion: return utf8 ("Project from a newer version");
                case model::LoadError::NotAProject:  return "Not a HEXADECA project";
                case model::LoadError::Corrupt:      return utf8 ("Damaged project");
                case model::LoadError::Unreadable:   return "Unreadable file";
                case model::LoadError::None:         break;
            }

            return {};
        }

        juce::String projectPattern() { return juce::String ("*") + model::kProjectFileExtension; }
    }

    // ---- Menu du projet ------------------------------------------------------------------------------

    void DecaTrackEditor::showProjectMenu (juce::Rectangle<float> screenBounds)
    {
        auto& engine = processor.getEngine();
        engine.retryFailedSamples(); // un disque rebranché depuis : ses samples sont rechargés
        const bool standalone = processor.wrapperType == juce::AudioProcessor::wrapperType_Standalone;
        const auto file = toFile (engine.projectFile());
        const int missing = engine.missingSampleCount();
        const auto name = file == juce::File() ? juce::String ("Untitled project") : file.getFileNameWithoutExtension();
        const auto shortcut = [standalone] (const char* keys) { return standalone ? juce::String ("   ") + keys : juce::String(); };

        juce::PopupMenu menu;
        menu.addSectionHeader (name + (engine.projectModified() ? " *" : ""));
        menu.addItem (kNewEmpty, "New project (empty)" + shortcut (DECATRACK_COMMAND_KEY "+N"));
        menu.addItem (kNewDemo, "New project (demo)");
        menu.addItem (kOpen, "Open..." + shortcut (DECATRACK_COMMAND_KEY "+O"));

        // Les Sets externes importés en dernier : un clic les réimporte, leurs samples sont déjà localisés.
        const auto recent = RecentImports().entries();
        juce::PopupMenu recentMenu;

        for (std::size_t i = 0; i < recent.size(); ++i)
            recentMenu.addItem (kRecentFirst + static_cast<int> (i), recent[i].folder.getFileName(),
                                recent[i].folder.isDirectory());

        if (! recent.empty())
        {
            recentMenu.addSeparator();
            recentMenu.addItem (kClearRecent, "Clear list");
        }

        menu.addSubMenu ("Open recent", recentMenu, ! recent.empty());
        menu.addItem (kSave, "Save" + shortcut (DECATRACK_COMMAND_KEY "+S"));
        menu.addItem (kSaveAs, "Save as..." + shortcut (DECATRACK_COMMAND_KEY "+Shift+S"));
        menu.addItem (kImport, "Import external Set project..." + shortcut (DECATRACK_COMMAND_KEY "+I"));
        menu.addItem (kExport, "Export (project and samples)...");
        menu.addSeparator();
        menu.addItem (kOctaMode, "Octatrack behaviour", true, project.octatrack);

        // En mode seulement, et une fois toutes les pistes conformes.
        if (project.octatrack)
        {
            const auto toFix = static_cast<int> (session::octaViolations (project).size());
            menu.addItem (kExportSet, "Export Octatrack Set..." + (toFix > 0 ? "   (" + juce::String (toFix) + " to fix)" : juce::String()),
                          toFix == 0);
        }

        menu.addSeparator();
        menu.addItem (kRelink, "Locate missing samples (" + juce::String (missing) + ")...", missing > 0);

        const auto area = localAreaToGlobal (ui::toWindow (screenBounds, scale).toNearestInt());
        juce::Component::SafePointer<DecaTrackEditor> safe (this);

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (area).withParentComponent (this),
                            [safe, recent] (int item)
        {
            if (safe == nullptr)
                return;

            if (item >= kRecentFirst && item - kRecentFirst < static_cast<int> (recent.size()))
            {
                const auto entry = recent[static_cast<std::size_t> (item - kRecentFirst)];
                std::vector<std::pair<std::string, std::filesystem::path>> known;

                for (const auto& [stored, found] : entry.samples)
                    known.emplace_back (stored.toStdString(), session::pathFromUtf8 (found.toStdString()));

                safe->confirmDiscard ([safe, entry, known = std::move (known)]
                {
                    safe->importSet (entry.folder, entry.audioFolder, known);
                });
                return;
            }

            switch (item)
            {
                case kNewEmpty: safe->confirmDiscard ([safe] { safe->newProject (false); }); break;
                case kNewDemo:  safe->confirmDiscard ([safe] { safe->newProject (true); }); break;
                case kOpen:     safe->chooseProjectToOpen(); break;
                case kSave:     safe->saveProject (false); break;
                case kSaveAs:   safe->saveProject (true); break;
                case kRelink:   safe->chooseSampleFolder(); break;
                case kImport:   safe->confirmDiscard ([safe] { safe->chooseSetToImport(); }); break;
                case kExport:   safe->chooseExportFolder(); break;
                case kOctaMode: safe->toggleOctaMode(); break;
                case kExportSet: safe->chooseSetExportFolder(); break;
                case kClearRecent: RecentImports().clear(); break;
                default:        break;
            }
        });
    }

    bool DecaTrackEditor::handleProjectKey (const juce::KeyPress& key)
    {
        // Dans un DAW, ces raccourcis appartiennent à l'hôte.
        if (processor.wrapperType != juce::AudioProcessor::wrapperType_Standalone || ! key.getModifiers().isCommandDown())
            return false;

        const int code = key.getKeyCode();

        if (code == 'S')
            saveProject (key.getModifiers().isShiftDown());
        else if (code == 'O')
            chooseProjectToOpen();
        else if (code == 'N')
            confirmDiscard ([this] { newProject (false); });
        else if (code == 'I') // import d'un Set externe, comme le menu du projet
            confirmDiscard ([this] { chooseSetToImport(); });
        else
            return false;

        return true;
    }

    // ---- Nouveau, ouvrir, enregistrer -------------------------------------------------------------

    void DecaTrackEditor::confirmDiscard (std::function<void()> then)
    {
        if (! processor.getEngine().projectModified())
        {
            then();
            return;
        }

        const auto options = juce::MessageBoxOptions()
                                 .withIconType (juce::MessageBoxIconType::QuestionIcon)
                                 .withTitle ("HEXADECA")
                                 .withMessage (utf8 ("The project has unsaved changes. Discard them?"))
                                 .withButton ("Discard", 1)
                                 .withButton ("Cancel", 0)
                                 .withAssociatedComponent (this);
        juce::Component::SafePointer<DecaTrackEditor> safe (this);

        juce::AlertWindow::showAsync (options, [safe, then = std::move (then)] (int result)
        {
            if (safe != nullptr && result == 1)
                then();
        });
    }

    void DecaTrackEditor::projectReplaced (const juce::String& text)
    {
        lockStep = -1;
        chainDraft.clear();
        stepMode = StepMode::Trig;
        shownSlot = -2; // relit l'état du sample
        refreshProject();
        refreshSample();
        showMessage (text);
        hardwareView->showOctaListIfNeeded(); // projet ouvert en mode Octatrack
    }

    void DecaTrackEditor::newProject (bool withDemoKit)
    {
        processor.newProject (withDemoKit);
        projectReplaced ("NEW PROJECT");
    }

    void DecaTrackEditor::chooseProjectToOpen()
    {
        juce::Component::SafePointer<DecaTrackEditor> safe (this);

        confirmDiscard ([safe]
        {
            const auto current = toFile (safe->processor.getEngine().projectFile());
            const auto start = current == juce::File() ? juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                                                       : current.getParentDirectory();
            safe->chooser = std::make_unique<juce::FileChooser> ("Open a project", start, projectPattern());
            safe->chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                        [safe] (const juce::FileChooser& fc)
            {
                if (safe != nullptr && fc.getResult() != juce::File())
                    safe->openProjectFile (fc.getResult());
            });
        });
    }

    void DecaTrackEditor::openProjectFile (const juce::File& file)
    {
        const auto error = processor.openProject (toPath (file));

        if (error != model::LoadError::None)
        {
            showMessage (loadErrorText (error));
            return;
        }

        projectReplaced ("OPENED " + file.getFileNameWithoutExtension());
        warnMissingSamples();
    }

    void DecaTrackEditor::saveProject (bool chooseFile)
    {
        const auto current = toFile (processor.getEngine().projectFile());

        if (! chooseFile && current != juce::File())
        {
            saveProjectFile (current);
            return;
        }

        const auto start = current == juce::File()
                               ? juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                                     .getChildFile (juce::String ("Project") + model::kProjectFileExtension)
                               : current;
        chooser = std::make_unique<juce::FileChooser> ("Save the project", start, projectPattern());
        juce::Component::SafePointer<DecaTrackEditor> safe (this);

        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
                              [safe] (const juce::FileChooser& fc)
        {
            if (safe != nullptr && fc.getResult() != juce::File())
                safe->saveProjectFile (fc.getResult().withFileExtension (model::kProjectFileExtension));
        });
    }

    void DecaTrackEditor::saveProjectFile (const juce::File& file)
    {
        const bool saved = processor.saveProject (toPath (file));
        refreshProject();
        refreshProjectTitle(); // enregistré sous le même nom : la révision n'a pas changé
        showMessage (saved ? juce::String (utf8 ("SAVED ")) + file.getFileNameWithoutExtension()
                           : utf8 ("Save failed"));
    }

    // ---- Export : le projet et les samples qu'il utilise, dans un dossier --------------------------------

    void DecaTrackEditor::chooseExportFolder()
    {
        chooser = std::make_unique<juce::FileChooser> (
            "Export folder (a folder named after the project is created inside)",
            processor.getSettings().lastFolder (UserSettings::Chooser::Export,
                                                juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)));
        juce::Component::SafePointer<DecaTrackEditor> safe (this);

        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [safe] (const juce::FileChooser& fc)
        {
            if (safe == nullptr || fc.getResult() == juce::File())
                return;

            safe->processor.getSettings().setLastFolder (UserSettings::Chooser::Export, fc.getResult());
            safe->exportProjectTo (fc.getResult());
        });
    }

    void DecaTrackEditor::exportProjectTo (const juce::File& parent)
    {
        auto project = processor.getEngine().project(); // copie : l'export ne touche pas au projet en cours
        const auto where = toPath (parent);
        juce::Component::SafePointer<DecaTrackEditor> safe (this);
        showMessage ("EXPORTING...");

        // Les copies de fichiers peuvent être longues : un thread à part, qui ne garde que des copies.
        std::thread ([safe, project = std::move (project), where]
        {
            int lastShown = -1;
            const auto result = session::exportProject (project, where, [&] (const session::ExportProgress& p)
            {
                if (p.done != lastShown && p.total > 0)
                {
                    lastShown = p.done;
                    juce::MessageManager::callAsync ([safe, p]
                    {
                        if (safe != nullptr)
                            safe->showMessage ("EXPORTING " + juce::String (p.done) + "/" + juce::String (p.total));
                    });
                }

                return true;
            });

            juce::MessageManager::callAsync ([safe, result]
            {
                if (safe == nullptr)
                    return;

                if (! result.ok)
                {
                    safe->showMessage ("Export failed");
                    return;
                }

                safe->showMessage ("EXPORTED " + juce::String (result.copied) + " sample(s) to "
                                   + toFile (result.folder).getFileName());

                if (result.missing.empty() && result.failed.empty())
                    return;

                juce::String text = toFile (result.folder).getFullPathName() + "\n";

                for (const auto& file : result.missing)
                    text += "\nMissing : " + juce::String::fromUTF8 (file.data(), (int) file.size());

                for (const auto& file : result.failed)
                    text += "\nCould not copy : " + juce::String::fromUTF8 (file.data(), (int) file.size());

                juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                                  .withIconType (juce::MessageBoxIconType::WarningIcon)
                                                  .withTitle ("Export")
                                                  .withMessage (text)
                                                  .withButton ("Close", 0)
                                                  .withAssociatedComponent (safe.getComponent()),
                                              nullptr);
            });
        }).detach();
    }

    // ---- Samples introuvables ----------------------------------------------------------------------

    void DecaTrackEditor::warnMissingSamples()
    {
        if (const int missing = processor.getEngine().missingSampleCount(); missing > 0)
            showMessage (juce::String (missing) + " sample(s) missing : project menu > Locate");
    }

    void DecaTrackEditor::chooseSampleFolder()
    {
        chooser = std::make_unique<juce::FileChooser> ("Sample folder (subfolders included)",
                                                       toFile (processor.getEngine().projectFile()).getParentDirectory());
        juce::Component::SafePointer<DecaTrackEditor> safe (this);

        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [safe] (const juce::FileChooser& fc)
        {
            if (safe == nullptr || fc.getResult() == juce::File())
                return;

            const int found = safe->processor.relinkSamples (toPath (fc.getResult()));
            const int left = safe->processor.getEngine().missingSampleCount();
            safe->projectReplaced (juce::String (found) + utf8 (" sample(s) found, ")
                                   + juce::String (left) + utf8 (" missing"));
        });
    }

    // ---- SAVE / RELOAD Part ------------------------------------------------------------------------

    void DecaTrackEditor::pressSavePart()
    {
        const auto ref = editRef();
        const int part = pattern().partIndex;
        const auto name = "PART " + juce::String (part + 1);

        processor.editProject ("Save " + name.toStdString(),
                               [&] (model::Project& p) { session::savePart (p, ref.bank, part); });
        refreshProject();
        showMessage (name + utf8 (" saved"));
    }

    void DecaTrackEditor::pressReloadPart()
    {
        const auto ref = editRef();
        const int part = pattern().partIndex;
        const auto name = "PART " + juce::String (part + 1);

        if (! session::partSaved (project, ref.bank, part))
        {
            showMessage (name + utf8 (" was never saved (SAVE Part)"));
            return;
        }

        if (refuseContent (session::reloadPartBlocker (project, ref.bank, part), name + " NOT RELOADED"))
            return;

        processor.editProject ("Reload " + name.toStdString(),
                               [&] (model::Project& p) { session::reloadPart (p, ref.bank, part); });
        refreshProject();
        refreshSample();
        showMessage (name + utf8 (" reloaded"));
    }
}
