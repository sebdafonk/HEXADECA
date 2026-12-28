#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "SampleBrowser.h"

#include <decatrack/core/session/SlotEditing.h>

// Navigateur de samples : ouverture, parcours, pré-écoute et chargement.
namespace decatrack
{
    namespace
    {
        std::filesystem::path pathOf (const juce::File& file)
        {
            return std::filesystem::path (file.getFullPathName().toWideCharPointer());
        }
    }

    void DecaTrackEditor::openBrowser (int slot, bool streamed)
    {
        auto& state = *browser;
        auto& settings = processor.getSettings();
        state.slot = slot;
        state.streamed = streamed;
        state.autoPlay = settings.previewAuto();
        sliceEditor = false;
        state.open = true;

        // Les dossiers de samples d'abord, puis les dossiers habituels et les disques.
        state.places.clear();
        state.placesScroll = 0;

        const auto add = [&state] (const juce::String& name, const juce::File& folder)
        {
            for (const auto& place : state.places)
                if (place.second == folder)
                    return;

            if (folder.isDirectory())
                state.places.push_back ({ name, folder });
        };

        for (const auto& path : processor.sampleFolders())
            add (juce::File (path).getFileName(), juce::File (path));

        add ("Desktop", juce::File::getSpecialLocation (juce::File::userDesktopDirectory));
        add ("Music", juce::File::getSpecialLocation (juce::File::userMusicDirectory));
        add ("Documents", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory));
        add ("Downloads", juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Downloads"));

        juce::Array<juce::File> drives;
        juce::File::findFileSystemRoots (drives);

        for (const auto& drive : drives)
            add (drive.getFullPathName(), drive);

       #if JUCE_MAC
        // Une seule racine sous macOS : les disques et les clés sont montés dans /Volumes.
        for (const auto& volume : juce::File ("/Volumes").findChildFiles (juce::File::findDirectories, false))
            add (volume.getFileName(), volume);
       #endif

        const auto fallback = state.places.empty() ? juce::File::getSpecialLocation (juce::File::userHomeDirectory)
                                                   : state.places.front().second;
        browseTo (settings.lastFolder (UserSettings::Chooser::Browser, fallback));
    }

    void DecaTrackEditor::closeBrowser()
    {
        if (! browser->open)
            return;

        browser->open = false;
        processor.getEngine().preview().stop();
        repaint();
    }

    void DecaTrackEditor::browseTo (const juce::File& folder)
    {
        auto& state = *browser;
        const auto previous = state.folder;
        state.folder = folder;
        state.entries = session::listFolder (pathOf (folder));

        const auto parent = folder.getParentDirectory();
        state.hasParent = parent != folder && parent.isDirectory();

        if (state.hasParent)
            state.entries.insert (state.entries.begin(), { pathOf (parent), "..", true });

        state.details.assign (state.entries.size(), std::nullopt);
        state.selected = -1;
        state.scroll = 0;

        // En remontant, le dossier quitté reste choisi.
        for (int i = 0; i < (int) state.entries.size(); ++i)
            if (previous != juce::File() && state.entries[(size_t) i].path == pathOf (previous))
            {
                state.selected = i;
                state.scroll = juce::jmax (0, i - ui::SampleBrowser::kRows / 2);
            }

        processor.getSettings().setLastFolder (UserSettings::Chooser::Browser, folder);
        repaint();
    }

    void DecaTrackEditor::browserSelect (int index)
    {
        auto& state = *browser;

        if (index < 0 || index >= (int) state.entries.size())
            return;

        state.selected = index;
        state.scroll = juce::jlimit (juce::jmax (0, index - ui::SampleBrowser::kRows + 1), index, state.scroll);

        if (const auto file = state.selectedFile(); file != juce::File())
            processor.getEngine().preview().load (pathOf (file), state.autoPlay);
        else
            processor.getEngine().preview().stop();

        repaint();
    }

    void DecaTrackEditor::browserScroll (bool places, int rows)
    {
        auto& state = *browser;
        const int count = places ? (int) state.places.size() : (int) state.entries.size();
        auto& scroll = places ? state.placesScroll : state.scroll;
        scroll = juce::jlimit (0, juce::jmax (0, count - ui::SampleBrowser::kRows), scroll + rows);
        repaint();
    }

    void DecaTrackEditor::browserActivate()
    {
        auto& state = *browser;

        if (state.selected < 0 || state.selected >= (int) state.entries.size())
            return;

        const auto& entry = state.entries[(size_t) state.selected];

        if (entry.folder)
            browseTo (juce::File (juce::String (entry.path.wstring().c_str())));
        else
            browserLoad();
    }

    void DecaTrackEditor::browserParent()
    {
        if (browser->hasParent)
            browseTo (browser->folder.getParentDirectory());
    }

    void DecaTrackEditor::browserLoad()
    {
        const auto& state = *browser;
        const auto file = state.selectedFile();

        if (file == juce::File())
        {
            showMessage ("CHOOSE A FILE");
            return;
        }

        if (state.slot >= 0)
            loadSlots ({ file.getFullPathName() }, state.slot, state.streamed);
        else
            loadFiles ({ file.getFullPathName() }, selectedTrack);
    }

    void DecaTrackEditor::browserPlay()
    {
        const auto file = browser->selectedFile();

        if (file != juce::File())
            processor.getEngine().preview().load (pathOf (file), true); // déjà chargé : rejoué
    }

    void DecaTrackEditor::browserAddFolder()
    {
        processor.addSampleFolder (browser->folder.getFullPathName());
        showMessage ("SAMPLE FOLDER ADDED");
        const bool streamed = browser->streamed;
        const int slot = browser->slot;
        const auto folder = browser->folder;
        openBrowser (slot, streamed); // la liste de gauche la montre
        browseTo (folder);
    }

    void DecaTrackEditor::browserSystemDialog()
    {
        const int slot = browser->slot;
        closeBrowser();

        if (slot >= 0)
            chooseSlotFileDialog();
        else
            openFileChooser();
    }

    void DecaTrackEditor::setPreviewLevel (float db)
    {
        auto& preview = processor.getEngine().preview();
        preview.setLevelDb (db);
        processor.getSettings().setPreviewLevel (preview.levelDb());
        repaint();
    }

    void DecaTrackEditor::togglePreviewCue()
    {
        auto& preview = processor.getEngine().preview();
        preview.setCue (! preview.cue());
        processor.getSettings().setPreviewCue (preview.cue());
        showMessage (preview.cue() ? "PREVIEW ON CUE OUTPUT" : "PREVIEW ON MAIN OUTPUT");
    }

    void DecaTrackEditor::togglePreviewAuto()
    {
        browser->autoPlay = ! browser->autoPlay;
        processor.getSettings().setPreviewAuto (browser->autoPlay);
        repaint();
    }

    bool DecaTrackEditor::handleBrowserKey (const juce::KeyPress& key)
    {
        const auto mods = key.getModifiers();

        if (! browser->open || mods.isShiftDown() || mods.isCommandDown() || mods.isAltDown())
            return false;

        const int code = key.getKeyCode();
        const int count = (int) browser->entries.size();

        if (code == juce::KeyPress::upKey || code == juce::KeyPress::downKey)
        {
            const int next = browser->selected + (code == juce::KeyPress::downKey ? 1 : -1);
            browserSelect (juce::jlimit (0, juce::jmax (0, count - 1), next));
        }
        else if (code == juce::KeyPress::leftKey || code == juce::KeyPress::backspaceKey)
            browserParent();
        else if (code == juce::KeyPress::rightKey)
        {
            if (browser->selected >= 0 && browser->selected < count && browser->entries[(size_t) browser->selected].folder)
                browserActivate();
        }
        else if (code == juce::KeyPress::returnKey)
            browserActivate();
        else if (code == juce::KeyPress::escapeKey)
            closeBrowser();
        else
            return false;

        return true;
    }

    // Minuteur : lecture du disque terminée, tête de lecture de la pré-écoute.
    void DecaTrackEditor::refreshBrowser()
    {
        auto& state = *browser;

        if (! state.open)
            return;

        const auto& preview = processor.getEngine().preview();
        const bool playingNow = preview.playing();

        if (preview.version() != state.shownVersion || playingNow || state.wasPlaying)
            repaint();

        state.shownVersion = preview.version();
        state.wasPlaying = playingNow;
    }
}
