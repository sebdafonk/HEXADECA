#include "InspectorView.h"
#include "GridStyle.h"
#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "SampleBrowser.h"

// Inspecteur : le navigateur de samples (dossiers, fichiers, pré-écoute), à la place des panneaux.
namespace decatrack::ui
{
    using grid::lcd;
    using grid::mono;
    using grid::text;

    namespace
    {
        constexpr float kListTop = 248.0f, kRowHeight = 22.0f, kBarTop = 474.0f, kBarHeight = 32.0f;
        constexpr float kDragStart = 8.0f;

        const juce::Rectangle<float> kPlaces { 18.0f, kListTop, 210.0f, kRowHeight * SampleBrowser::kRows };
        const juce::Rectangle<float> kFiles { 236.0f, kListTop, 1046.0f, kRowHeight * SampleBrowser::kRows };
        const juce::Rectangle<float> kWave { 236.0f, kBarTop, 510.0f, kBarHeight };
        const juce::Rectangle<float> kAuto { 754.0f, kBarTop, 64.0f, kBarHeight };
        const juce::Rectangle<float> kPlay { 822.0f, kBarTop, 64.0f, kBarHeight };
        const juce::Rectangle<float> kStop { 890.0f, kBarTop, 64.0f, kBarHeight };
        const juce::Rectangle<float> kLevel { 958.0f, kBarTop, 110.0f, kBarHeight };
        const juce::Rectangle<float> kOut { 1072.0f, kBarTop, 96.0f, kBarHeight };
        const juce::Rectangle<float> kLoad { 1184.0f, kBarTop, 98.0f, kBarHeight };
        const juce::Rectangle<float> kSystem { 1010.0f, 212.0f, 90.0f, 30.0f };
        const juce::Rectangle<float> kAddFolder { 1106.0f, 212.0f, 96.0f, 30.0f };
        const juce::Rectangle<float> kClose { 1208.0f, 212.0f, 68.0f, 30.0f };

        juce::Rectangle<float> rowOf (juce::Rectangle<float> list, int row) noexcept
        {
            return { list.getX(), list.getY() + kRowHeight * (float) row, list.getWidth(), kRowHeight };
        }

        juce::String secondsText (double seconds)
        {
            return seconds < 60.0 ? juce::String (seconds, 2) + " s"
                                  : juce::String ((int) seconds / 60) + ":" + juce::String ((int) seconds % 60).paddedLeft ('0', 2);
        }

        juce::String fromPath (const std::filesystem::path& path) { return juce::String (path.wstring().c_str()); }
    }

    // ---- Souris ----------------------------------------------------------------------------------

    void InspectorView::pressBrowser (juce::Point<float> pos)
    {
        auto& state = *editor.browser;
        auto& preview = editor.processor.getEngine().preview();
        browserDrag = -1;

        if (kFiles.contains (pos))
        {
            const int index = state.scroll + (int) ((pos.y - kFiles.getY()) / kRowHeight);

            if (index >= (int) state.entries.size())
                return;

            editor.browserSelect (index);

            if (state.entries[(size_t) index].folder)
                editor.browserActivate(); // un dossier s'ouvre au clic
            else
            {
                browserDrag = index;
                dragStart = pos;
            }
        }
        else if (kPlaces.contains (pos))
        {
            const int index = state.placesScroll + (int) ((pos.y - kPlaces.getY()) / kRowHeight);

            if (index < (int) state.places.size())
                editor.browseTo (state.places[(size_t) index].second);
        }
        else if (kAuto.contains (pos))
            editor.togglePreviewAuto();
        else if (kPlay.contains (pos))
            editor.browserPlay();
        else if (kStop.contains (pos))
            preview.stop();
        else if (kLevel.contains (pos))
        {
            drag = Drag::PreviewLevel;
            dragStartValue = preview.levelDb();
            dragStartY = pos.y;
        }
        else if (kOut.contains (pos))
            editor.togglePreviewCue();
        else if (kLoad.contains (pos))
            editor.browserLoad();
        else if (kSystem.contains (pos))
            editor.browserSystemDialog();
        else if (kAddFolder.contains (pos))
            editor.browserAddFolder();
        else if (kClose.contains (pos))
            editor.closeBrowser();
    }

    void InspectorView::dragBrowser (juce::Point<float> pos, const juce::MouseEvent& e)
    {
        if (drag == Drag::PreviewLevel)
            editor.setPreviewLevel (juce::roundToInt (dragStartValue + (dragStartY - pos.y) * 0.25f) * 1.0f);
        else if (browserDrag >= 0 && pos.getDistanceFrom (dragStart) > kDragStart) // vers une piste
        {
            const auto inEditor = e.getEventRelativeTo (&editor).getPosition();
            editor.fileDragMove ({}, inEditor.x, inEditor.y);
            setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        }
    }

    void InspectorView::releaseBrowser (const juce::MouseEvent& e)
    {
        if (browserDrag >= 0 && toBase (e.position).getDistanceFrom (dragStart) > kDragStart)
        {
            const auto file = editor.browser->selectedFile();
            setMouseCursor (juce::MouseCursor::NormalCursor);

            // Lâché hors du navigateur : la piste visée (sa ligne ou son pad).
            if (! getLocalBounds().toFloat().contains (e.position) && file != juce::File())
            {
                const auto inEditor = e.getEventRelativeTo (&editor).getPosition();

                if (editor.trackAt (ui::fromWindow (inEditor.toFloat(), editor.scale)) >= 0)
                    editor.filesDropped ({ file.getFullPathName() }, inEditor.x, inEditor.y);
            }

            editor.fileDragExit ({});
        }

        browserDrag = -1;
    }

    void InspectorView::doubleClickBrowser (juce::Point<float> pos)
    {
        auto& state = *editor.browser;

        if (kLevel.contains (pos))
            editor.setPreviewLevel (-6.0f);
        else if (kFiles.contains (pos) && state.selectedFile() != juce::File())
            editor.browserLoad(); // double-clic sur un fichier : il est chargé
    }

    void InspectorView::wheelBrowser (juce::Point<float> pos, float delta)
    {
        editor.browserScroll (pos.x < kFiles.getX(), delta > 0.0f ? -2 : 2);
    }

    // ---- Dessin ----------------------------------------------------------------------------------

    void InspectorView::drawBrowser (juce::Graphics& g) const
    {
        auto& state = *editor.browser;
        const auto& preview = editor.processor.getEngine().preview();
        const auto status = preview.status();

        lcd (g, { 490.0f, 212.0f, 514.0f, 30.0f });
        text (g, state.folder.getFullPathName(), { 500.0f, 212.0f, 494.0f, 30.0f }, mono (12.0f), colours::lcdInk,
              juce::Justification::centredLeft);
        drawKey (g, { ControlKind::Key, kSystem, "SYSTEM...", {}, -1 }, {});
        drawKey (g, { ControlKind::Key, kAddFolder, "+ FOLDER", {}, -1 }, {});
        drawKey (g, { ControlKind::Key, kClose, "CLOSE", {}, -1, Icon::None, true }, {});

        lcd (g, kPlaces);

        for (int row = 0; row < SampleBrowser::kRows && state.placesScroll + row < (int) state.places.size(); ++row)
        {
            const auto& place = state.places[(size_t) (state.placesScroll + row)];
            const bool current = place.second == state.folder;
            text (g, place.first, rowOf (kPlaces, row).reduced (10.0f, 0.0f), mono (13.0f, current),
                  current ? colours::accent : colours::lcdInk, juce::Justification::centredLeft);
        }

        lcd (g, kFiles);

        for (int row = 0; row < SampleBrowser::kRows && state.scroll + row < (int) state.entries.size(); ++row)
        {
            const int index = state.scroll + row;
            const auto& item = state.entries[(size_t) index];
            const auto box = rowOf (kFiles, row);
            const bool current = index == state.selected;

            if (current)
            {
                g.setColour (colours::accent.withAlpha (0.25f));
                g.fillRect (box.reduced (2.0f, 1.0f));
            }

            const auto name = juce::String::fromUTF8 (item.name.c_str());
            text (g, item.folder && name != ".." ? name + "/" : name, box.reduced (10.0f, 0.0f).withTrimmedRight (240.0f),
                  mono (13.0f, current), item.folder ? colours::teal : colours::lcdInk, juce::Justification::centredLeft);

            if (item.folder)
                continue;

            auto& details = state.details[(size_t) index]; // en-tête lu une fois, à l'affichage

            if (! details.has_value())
            {
                const auto info = session::readFileDetails (item.path);
                details = info ? secondsText (info->seconds) + "    " + juce::String (info->sampleRate / 1000.0, 1) + "k    "
                                     + (info->channels > 1 ? "stereo" : "mono")
                               : juce::String();
            }

            text (g, *details, box.withTrimmedRight (12.0f).removeFromRight (230.0f), mono (12.0f), colours::lcdInk.withAlpha (0.7f),
                  juce::Justification::centredRight);
        }

        if (state.entries.size() == (size_t) (state.hasParent ? 1 : 0))
            text (g, "No folder or audio file here", rowOf (kFiles, 2), mono (13.0f), colours::lcdInk.withAlpha (0.6f));

        // La cible du chargement.
        const auto target = state.slot >= 0 ? "SLOT " + juce::String (state.slot + 1).paddedLeft ('0', 3)
                                            : "T" + juce::String (editor.selectedTrack + 1);
        text (g, "LOAD TO " + target, { 18.0f, kBarTop, 210.0f, kBarHeight }, mono (13.0f, true), colours::teal,
              juce::Justification::centredLeft);

        lcd (g, kWave);
        const auto file = state.selectedFile();
        const bool shown = file != juce::File() && fromPath (status.file) == file.getFullPathName();

        if (shown && status.clip != nullptr)
        {
            const auto wave = kWave.reduced (6.0f, 3.0f);
            const auto& columns = status.clip->overview;
            const float width = wave.getWidth() / (float) juce::jmax (1, (int) columns.size());
            g.setColour (colours::teal);

            for (size_t i = 0; i < columns.size(); ++i)
            {
                const float height = juce::jmax (1.0f, columns[i] * wave.getHeight());
                g.fillRect (wave.getX() + width * (float) i, wave.getCentreY() - height * 0.5f, width, height);
            }

            if (preview.playing())
            {
                g.setColour (colours::accent);
                g.fillRect (wave.getX() + preview.position() * wave.getWidth(), kWave.getY() + 2.0f, 2.0f, kWave.getHeight() - 4.0f);
            }

            text (g, secondsText (status.clip->totalSeconds), kWave.reduced (8.0f, 2.0f).removeFromTop (12.0f), mono (10.0f),
                  colours::lcdInk, juce::Justification::centredRight);
        }
        else
        {
            const auto message = ! shown ? juce::String ("Click a file to hear it  -  arrows: next  -  Enter: load")
                                 : status.loading ? juce::String ("Reading...")
                                                  : juce::String::fromUTF8 (status.error.c_str());
            text (g, message, kWave, mono (12.0f), colours::lcdInk.withAlpha (0.7f));
        }

        KeyLook autoLook;
        autoLook.light = colours::teal;
        autoLook.glow = state.autoPlay ? 1.0f : 0.0f;
        drawKey (g, { ControlKind::Key, kAuto, "AUTO", {}, -1 }, autoLook);
        drawKey (g, { ControlKind::Key, kPlay, "PLAY", {}, -1 }, {});
        drawKey (g, { ControlKind::Key, kStop, "STOP", {}, -1 }, {});

        lcd (g, kLevel);
        text (g, "VOL " + juce::String (juce::roundToInt (preview.levelDb())) + " dB", kLevel, mono (12.0f), colours::lcdInk);
        drawKey (g, { ControlKind::Key, kOut, preview.cue() ? "TO CUE" : "TO MAIN", {}, -1 }, {});
        drawKey (g, { ControlKind::Key, kLoad, "LOAD", {}, -1, Icon::None, true }, {});
    }
}
