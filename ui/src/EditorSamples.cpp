#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "hardware/HardwareView.h"

#include <decatrack/core/session/ControlMapping.h>
#include <decatrack/core/session/RexImport.h>
#include <decatrack/core/session/SlotEditing.h>

namespace decatrack
{
    namespace
    {
        constexpr int kMessageTicks = 60;        // 2 s à 30 Hz
        const char* const kAudioPatterns = "*.wav;*.wave;*.aif;*.aiff;*.aifc;*.rx2";

        juce::String utf8 (const char* text) { return juce::String (juce::CharPointer_UTF8 (text)); }
        std::string trackLabel (const char* what, int track) { return std::string (what) + " T" + std::to_string (track + 1); }

        bool isAudioFile (const juce::String& path)
        {
            return juce::File (path).hasFileExtension ("wav;wave;aif;aiff;aifc;rx2");
        }
    }

    // ---- Samples : sélecteur de fichiers et glisser-déposer ------------------------------------

    void DecaTrackEditor::showMessage (const juce::String& text)
    {
        message = text;
        messageTicks = kMessageTicks;
        repaint();
    }

    void DecaTrackEditor::loadFiles (const juce::StringArray& files, int firstTrack)
    {
        const auto ref = editRef();
        int track = juce::jlimit (0, kNumTracks - 1, firstTrack);
        int loaded = 0;
        juce::String last, rexError;
        std::vector<RexOffer> offers; // boucles REX chargées : trigs à proposer

        for (const auto& path : files)
        {
            if (track >= kNumTracks)
                break;

            if (! isAudioFile (path))
                continue;

            if (! project.allowsMachine (track, model::MachineType::Flex)) // mode Octatrack : piste MIDI
            {
                rexError = session::lockedMessage (track);
                break;
            }

            auto file = juce::File (path).getFullPathName().toStdString(); // UTF-8, comme le projet
            session::RexLoopInfo loop;
            const bool rex = session::isRexFile (file);

            if (rex)
            {
                std::string error;

                if (! session::convertRexFile (file, loop, error))
                {
                    rexError = juce::String (error) + " : " + juce::File (path).getFileName();
                    continue;
                }

                file = loop.wavFile;
            }

            int slot = -1;
            processor.editProject (trackLabel ("Sample", track), [&] (model::Project& p)
            {
                // Une boucle REX va toujours en Flex, découpée, piste réglée pour jouer les slices.
                slot = rex ? session::assignFlexSample (p, ref, track, file) : session::assignSample (p, ref, track, file);

                if (rex && slot >= 0)
                    session::prepareRexTrack (p, ref, track);
            });

            if (slot < 0)
            {
                showMessage ("No free slot");
                break;
            }

            if (rex)
            {
                RexOffer offer { track, {}, (int) loop.starts.size(), loop.droppedSlices, loop.bpm };

                if (session::planRexTrigs (loop, offer.placement))
                    offers.push_back (std::move (offer));
            }

            last = "T" + juce::String (track + 1) + " <- " + juce::File (path).getFileName();
            ++loaded;
            ++track;
        }

        if (loaded > 0)
        {
            selectedTrack = juce::jlimit (0, kNumTracks - 1, firstTrack);
            trackGroup = selectedTrack / ui::kTracksPerGroup;
            showMessage (loaded == 1 ? last : juce::String (loaded) + utf8 (" samples loaded"));
        }

        refreshProject();
        refreshSample();

        if (rexError.isNotEmpty())
            showMessage (rexError);

        if (! offers.empty())
            offerRexTrigs (ref, std::move (offers));
    }

    void DecaTrackEditor::openFileChooser()
    {
        const int track = selectedTrack;
        chooser = std::make_unique<juce::FileChooser> ("Sample for T" + juce::String (track + 1), juce::File(), kAudioPatterns);

        const auto chooserFlags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                           | juce::FileBrowserComponent::canSelectMultipleItems;

        juce::Component::SafePointer<DecaTrackEditor> safe (this);
        chooser->launchAsync (chooserFlags, [safe, track] (const juce::FileChooser& fc)
        {
            if (safe == nullptr)
                return;

            juce::StringArray paths;
            for (const auto& f : fc.getResults())
                paths.add (f.getFullPathName());

            safe->loadFiles (paths, track);
        });
    }

    bool DecaTrackEditor::isInterestedInFileDrag (const juce::StringArray& files)
    {
        if (importOverlay != nullptr)
            return false;

        for (const auto& f : files)
            if (isAudioFile (f))
                return true;

        return false;
    }

    void DecaTrackEditor::fileDragEnter (const juce::StringArray& files, int x, int y) { fileDragMove (files, x, y); }

    void DecaTrackEditor::fileDragMove (const juce::StringArray&, int x, int y)
    {
        const int target = trackAt (ui::fromWindow ({ (float) x, (float) y }, scale));
        if (target != dropTrack)
        {
            dropTrack = target;
            repaint();
        }
    }

    void DecaTrackEditor::fileDragExit (const juce::StringArray&)
    {
        dropTrack = -1;
        repaint();
    }

    void DecaTrackEditor::filesDropped (const juce::StringArray& files, int x, int y)
    {
        // Sur une ligne de piste : cette piste (puis les suivantes s'il y a plusieurs fichiers) ;
        // ailleurs : la piste sélectionnée.
        const auto pos = ui::fromWindow ({ (float) x, (float) y }, scale);
        const int target = trackAt (pos);
        dropTrack = -1;

        if (stepMode == StepMode::Slots && target < 0) // sur une case de la liste : ce slot, sinon le slot courant
        {
            const int cell = hardwareView->slotCellAt (pos);
            loadSlots (files, cell >= 0 ? slotPage * slotPageSize() + cell : juce::jmax (0, currentSlot()), currentListStreamed());
            return;
        }

        loadFiles (files, target >= 0 ? target : selectedTrack);
    }
}
