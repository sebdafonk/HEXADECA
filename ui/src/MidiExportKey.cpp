#include "MidiExportKey.h"
#include "PanelSkin.h"
#include "PanelRenderer.h"

#include <decatrack/core/session/BankEditing.h>

namespace decatrack
{
    namespace
    {
        enum MenuItem { kSaveFile = 1, kAllTracks, kOneTrack, kWholeChain, kAuto, kCycles = 100 };

        constexpr int kDragDistance = 5; // au-delà, le geste est un glisser et non un clic
        constexpr int kCycleChoices[] = { 1, 2, 4, 8, 16 };

        juce::String utf8 (const std::string& s) { return juce::String::fromUTF8 (s.data(), (int) s.size()); }
    }

    MidiExportKey::MidiExportKey (ui::Control c, std::function<Source()> s, std::function<void (const juce::String&)> m)
        : control (std::move (c)), source (std::move (s)), message (std::move (m))
    {
        setMouseClickGrabsKeyboardFocus (false); // les raccourcis restent à l'éditeur
    }

    void MidiExportKey::moveTo (juce::Rectangle<float> panelBounds, float newScale)
    {
        control.bounds = panelBounds;
        place (newScale);
        repaint();
    }

    void MidiExportKey::place (float newScale)
    {
        scale = newScale;
        setBounds (ui::toWindow (control.bounds, scale).toNearestInt());
    }

    void MidiExportKey::paint (juce::Graphics& g)
    {
        if (! down) // au repos, la touche est celle que l'éditeur dessine dessous
            return;

        std::optional<ui::ScopedHardwareSkin> skin;

        if (hardware)
            skin.emplace();

        g.addTransform (juce::AffineTransform::translation (-control.bounds.getX(), -control.bounds.getY()).scaled (scale));
        ui::KeyLook look;
        look.pressed = true;
        look.glow = 0.8f;
        ui::drawKey (g, control, look);
    }

    void MidiExportKey::mouseDown (const juce::MouseEvent& e)
    {
        held = source();
        held.trackOnly = held.trackOnly || e.mods.isShiftDown();
        down = true;
        dragged = false;
        repaint();
    }

    void MidiExportKey::mouseDrag (const juce::MouseEvent& e)
    {
        if (down && ! dragged && e.getDistanceFromDragStart() > kDragDistance)
        {
            dragged = true;
            startDrag();
        }
    }

    void MidiExportKey::mouseUp (const juce::MouseEvent&)
    {
        const bool clicked = down && ! dragged;
        release();

        if (clicked)
            showMenu();
    }

    void MidiExportKey::release()
    {
        down = false;
        repaint();
    }

    MidiExportKey::Export MidiExportKey::prepare (const Source& s) const
    {
        Export result;
        const auto& chain = s.project.selection.chain;
        result.options.patterns = wholeChain && ! chain.empty() ? chain : std::vector<int> { s.patternId };
        result.options.track = trackOnly || s.trackOnly ? s.track : midifile::kAllTracks;
        result.options.cycles = cycles;
        result.options.fill = s.fill;
        result.options.crossfader = s.crossfader;
        result.name = midifile::exportName (s.projectName, result.options);
        return result;
    }

    bool MidiExportKey::writeTo (const juce::File& file, const Source& s, const Export& what)
    {
        const auto sequence = midifile::exportSequence (s.project, what.options);

        if (sequence.numNotes() == 0)
        {
            message ("MIDI : NO TRIG");
            return false;
        }

        const auto bytes = midifile::writeMidiFile (sequence, what.options.track != midifile::kAllTracks);

        if (! file.getParentDirectory().createDirectory() || ! file.replaceWithData (bytes.data(), bytes.size()))
        {
            message (juce::String (juce::CharPointer_UTF8 ("MIDI EXPORT FAILED")));
            return false;
        }

        return true;
    }

    void MidiExportKey::startDrag()
    {
        const auto what = prepare (held);

        // Un dossier par glisser : le nom du clip reste propre, et un fichier déjà posé dans un
        // DAW qui le lit sur place n'est jamais réécrit.
        const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory)
                              .getChildFile ("HEXADECA")
                              .getChildFile (juce::String (juce::Time::currentTimeMillis()))
                              .getChildFile (juce::File::createLegalFileName (utf8 (what.name)) + ".mid");

        if (! writeTo (file, held, what))
            return;

        message ("MIDI : drag to your DAW");
        juce::Component::SafePointer<MidiExportKey> safe (this);

        // Sous Windows, le relâchement de la souris peut ne pas revenir à la touche.
        if (! juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this,
                                                                         [safe] { if (safe != nullptr) safe->release(); }))
            message ("MIDI : drag failed, click > Export .mid file");
    }

    void MidiExportKey::showMenu()
    {
        const auto& chain = held.project.selection.chain;
        const bool oneTrack = trackOnly || held.trackOnly;
        const auto what = prepare (held);
        const auto content = what.options.patterns.size() > 1
                                 ? "Chain (" + juce::String ((int) what.options.patterns.size()) + " patterns)"
                                 : "Pattern " + utf8 (session::patternName (held.patternId));

        juce::PopupMenu menu;
        menu.addSectionHeader ("MIDI " + content + " : drag the key to your DAW");
        menu.addItem (kSaveFile, "Export .mid file...");
        menu.addSeparator();
        menu.addItem (kAllTracks, "All tracks", true, ! oneTrack);
        menu.addItem (kOneTrack, "Track T" + juce::String (held.track + 1) + " only", true, oneTrack);

        if (! chain.empty())
            menu.addItem (kWholeChain, "Whole chain", true, wholeChain);

        menu.addSectionHeader ("Cycles");
        const int needed = midifile::autoCycles (held.project, what.options.patterns, what.options.track);
        menu.addItem (kAuto, "Auto (" + juce::String (needed) + ")", true, cycles == midifile::kAutoCycles);

        for (const int count : kCycleChoices)
            menu.addItem (kCycles + count, juce::String (count), true, cycles == count);

        juce::Component::SafePointer<MidiExportKey> safe (this);
        auto* parent = getParentComponent();

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withParentComponent (parent),
                            [safe] (int item)
        {
            if (safe == nullptr || item == 0)
                return;

            if (item == kSaveFile)
                safe->chooseFile();
            else if (item == kAllTracks || item == kOneTrack)
                safe->trackOnly = item == kOneTrack;
            else if (item == kWholeChain)
                safe->wholeChain = ! safe->wholeChain;
            else
                safe->cycles = item == kAuto ? midifile::kAutoCycles : item - kCycles;
        });
    }

    void MidiExportKey::chooseFile()
    {
        const auto what = prepare (held);
        const auto start = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                               .getChildFile (juce::File::createLegalFileName (utf8 (what.name)) + ".mid");
        chooser = std::make_unique<juce::FileChooser> ("Export as MIDI", start, "*.mid");
        juce::Component::SafePointer<MidiExportKey> safe (this);

        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
                              [safe, what] (const juce::FileChooser& fc)
        {
            if (safe == nullptr || fc.getResult() == juce::File())
                return;

            const auto file = fc.getResult().withFileExtension ("mid");

            if (safe->writeTo (file, safe->held, what))
                safe->message (juce::String (juce::CharPointer_UTF8 ("MIDI EXPORTED ")) + file.getFileNameWithoutExtension());
        });
    }
}
