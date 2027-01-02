#include "PluginEditor.h"
#include "hardware/HardwareView.h"
#include "PluginProcessor.h"

// Clic droit sur le nom du projet (écran PROJECT) : interface (grille ou façade), métronome et pré-compte, piste master, Sync avec le DAW, tempo du projet ou par pattern, et dossiers où chercher les samples introuvables (réglage de la machine, voir
// UserSettings). La recherche se fait aussi à chaque projet ouvert, importé ou rappelé par l'hôte.
namespace decatrack
{
    namespace
    {
        enum { kAddFolder = 1, kSearchNow, kTempoProject, kTempoPattern, kMasterTrack,
               kTempoSync, kMetronome, kGridView, kHardwareView, kManual, kAkaiFire, kFireHelp, kSlMk3, kSlHelp, kCountInFirst = 20, kRemoveFirst = 100 };

        juce::String utf8 (const char* text) { return juce::String (juce::CharPointer_UTF8 (text)); }
    }

    void DecaTrackEditor::showSampleFolderMenu (juce::Rectangle<float> screenBounds)
    {
        const auto folders = processor.sampleFolders();
        const int missing = processor.getEngine().missingSampleCount();

        juce::PopupMenu menu;
        const bool perPattern = project.patternTempo;
        menu.addSectionHeader ("Interface (Shift+X)");
        menu.addItem (kGridView, "Grid", true, ! hardwarePanel);
        menu.addItem (kHardwareView, "Hardware panel", true, hardwarePanel);

        // Version autonome seulement : dans un DAW, le Fire reste au DAW.
        if (processor.wrapperType == juce::AudioProcessor::wrapperType_Standalone)
        {
            juce::PopupMenu mapping; // les contrôleurs et leur aide
            mapping.addItem (kAkaiFire, "AKAI Fire", true, hardwareView->fireEnabled());
            mapping.addItem (kFireHelp, "AKAI FIRE HELP");
            mapping.addSeparator();
            mapping.addItem (kSlMk3, "SL MK3", true, hardwareView->slEnabled());
            mapping.addItem (kSlHelp, "SL MK3 HELP");
            menu.addSubMenu ("MAPPING", mapping);
        }
        menu.addSeparator();
        // En mode Octatrack, T8 est la piste master : la case est cochée et ne se change pas.
        menu.addItem (kMasterTrack, "T" + juce::String (project.masterTrackIndex() + 1) + " master track (processes the mix)",
                      ! project.octatrack, project.hasMaster());
        menu.addSectionHeader ("Tempo");
        const bool standalone = processor.wrapperType == juce::AudioProcessor::wrapperType_Standalone;
        menu.addItem (kTempoSync, "Sync tempo with DAW", ! standalone, ! standalone && project.tempoSync);
        menu.addItem (kTempoProject, "One tempo for the project", true, ! perPattern);
        menu.addItem (kTempoPattern, "One tempo per pattern", true, perPattern);
        menu.addSectionHeader ("Metronome");
        menu.addItem (kMetronome, "Metronome click", true, processor.metronomeOn());

        for (int bars = 0; bars <= Metronome::kMaxCountInBars; ++bars)
            menu.addItem (kCountInFirst + bars,
                          bars == 0 ? juce::String ("No count-in")
                                    : "Count-in: " + juce::String (bars) + (bars == 1 ? " bar" : " bars"),
                          true, processor.countInLength() == bars);

        menu.addSectionHeader ("Sample search folders");
        menu.addItem (kAddFolder, "Add folder...");

        for (int i = 0; i < folders.size(); ++i)
        {
            juce::PopupMenu actions;
            actions.addItem (kRemoveFirst + i, "Remove from list");
            menu.addSubMenu (folders[i], actions);
        }

        menu.addSeparator();
        menu.addItem (kSearchNow, "Search missing samples now (" + juce::String (missing) + ")",
                      missing > 0 && ! folders.isEmpty());
        menu.addSectionHeader ("Help");
        menu.addItem (kManual, "User manual (PDF)");

        const auto area = localAreaToGlobal (ui::toWindow (screenBounds, scale).toNearestInt());
        juce::Component::SafePointer<DecaTrackEditor> safe (this);

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (area).withParentComponent (this),
                            [safe, folders] (int item)
        {
            if (safe == nullptr)
                return;

            if (item == kMetronome)
            {
                const bool enabled = ! safe->processor.metronomeOn();
                safe->processor.setMetronome (enabled);
                safe->showMessage (enabled ? "METRONOME ON" : "METRONOME OFF");
            }
            else if (item >= kCountInFirst && item <= kCountInFirst + Metronome::kMaxCountInBars)
            {
                const int bars = item - kCountInFirst;
                safe->processor.setCountInLength (bars);
                safe->showMessage (bars == 0 ? juce::String ("NO COUNT-IN")
                                             : "COUNT-IN " + juce::String (bars) + (bars == 1 ? " BAR" : " BARS"));
            }
            else if (item == kManual)
                safe->openManual();
            else if (item == kFireHelp)
                safe->hardwareView->showFireHelp();
            else if (item == kSlHelp)
                safe->hardwareView->showSlHelp();
            else if (item == kSlMk3)
                safe->hardwareView->setSl (! safe->hardwareView->slEnabled(), true);
            else if (item == kAkaiFire)
                safe->hardwareView->setFire (! safe->hardwareView->fireEnabled(), true);
            else if (item == kGridView || item == kHardwareView)
                safe->setHardwarePanel (item == kHardwareView);
            else if (item == kMasterTrack)
                safe->toggleMasterTrack();
            else if (item == kTempoSync)
                safe->setTempoSync (! safe->project.tempoSync);
            else if (item == kTempoProject || item == kTempoPattern)
                safe->setTempoMode (item == kTempoPattern);
            else if (item == kAddFolder)
                safe->chooseSearchFolder();
            else if (item == kSearchNow)
                safe->searchSampleFolders();
            else if (item >= kRemoveFirst && item - kRemoveFirst < folders.size())
            {
                safe->processor.removeSampleFolder (folders[item - kRemoveFirst]);
                safe->refreshProject();
                safe->showMessage (utf8 ("FOLDER REMOVED"));
            }
        });
    }

    void DecaTrackEditor::setTempoMode (bool perPattern)
    {
        processor.editProject ("Tempo mode", [perPattern] (model::Project& p) { p.patternTempo = perPattern; });
        refreshProject();
        showMessage (perPattern ? "TEMPO PER PATTERN" : "PROJECT TEMPO");
    }

    void DecaTrackEditor::setTempoSync (bool sync)
    {
        processor.editProject ("Tempo sync", [sync] (model::Project& p) { p.tempoSync = sync; });
        refreshProject();
        showMessage (sync ? "SYNC ON : DAW TEMPO" : "SYNC OFF : PLUGIN TEMPO");
    }

    void DecaTrackEditor::toggleMasterTrack()
    {
        const bool master = ! project.masterTrack;
        processor.editProject ("Master track", [master] (model::Project& p) { p.masterTrack = master; });
        refreshProject();
        showMessage ("T" + juce::String (kNumTracks) + (master ? " MASTER TRACK" : " NORMAL TRACK"));
    }

    void DecaTrackEditor::chooseSearchFolder()
    {
        chooser = std::make_unique<juce::FileChooser> (
            utf8 ("Sample folder to add"),
            processor.getSettings().lastFolder (UserSettings::Chooser::SampleFolder, juce::File()));
        juce::Component::SafePointer<DecaTrackEditor> safe (this);

        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [safe] (const juce::FileChooser& fc)
        {
            if (safe == nullptr || fc.getResult() == juce::File())
                return;

            safe->processor.getSettings().setLastFolder (UserSettings::Chooser::SampleFolder, fc.getResult());
            safe->processor.addSampleFolder (fc.getResult().getFullPathName());
            safe->refreshProject();

            if (safe->processor.getEngine().missingSampleCount() > 0)
                safe->searchSampleFolders();
            else
                safe->showMessage (utf8 ("FOLDER ADDED"));
        });
    }

    void DecaTrackEditor::searchSampleFolders()
    {
        const int found = processor.relinkFromSampleFolders();
        const int left = processor.getEngine().missingSampleCount();
        projectReplaced (juce::String (found) + utf8 (" sample(s) found, ")
                         + juce::String (left) + utf8 (" missing"));
    }
}
