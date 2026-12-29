#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <decatrack/core/session/RexImport.h>
#include <decatrack/core/session/SlotEditing.h>

// Mode SLOTS des touches de pas (Maj + SLICE) : la réserve de 128 slots Flex (ou Static, pour une
// piste Static) du projet. Une touche choisit le slot de la piste, ou le verrouille sur le pas
// sélectionné, et le fait entendre ; LOAD charge dans le slot choisi.
namespace decatrack
{
    namespace
    {
        const char* const kSlotPatterns = "*.wav;*.wave;*.aif;*.aiff;*.aifc;*.rx2";
        // Slots d'une liste, les recorders (R1..) après les fichiers Flex (module 2.9).
        constexpr int listSize (bool streamed) { return streamed ? kNumStaticSlots : kNumFlexSlots + kNumRecorderSlots; }

        juce::String slotNumber (int slot)
        {
            return isRecorderSlot (slot) ? "R" + juce::String (recorderOfSlot (slot) + 1)
                                         : juce::String (slot + 1).paddedLeft ('0', 3);
        }

        juce::String fileName (const std::string& path)
        {
            return juce::File (juce::String::fromUTF8 (path.data(), (int) path.size())).getFileName();
        }
    }

    bool DecaTrackEditor::currentListStreamed() const
    {
        return sound (selectedTrack).machine == model::MachineType::Static;
    }

    int DecaTrackEditor::currentSlot() const
    {
        return session::stepSlot (project, editRef(), selectedTrack, lockStep);
    }

    void DecaTrackEditor::pressSlotStep (int key)
    {
        releasePlayedKey();

        const int slot = slotPage * slotPageSize() + key;

        if (slot >= listSize (currentListStreamed()))
            return;

        const int track = selectedTrack;
        const int step = lockStep;
        const auto ref = editRef();

        if (step >= 0 && ! recOn())
        {
            showRecOff();
            return;
        }

        if (step >= 0) // verrou de sample du pas ; le slot de la part l'enlève
        {
            if (model::isLiveMachine (sound (track).machine))
            {
                showMessage ("NO SAMPLE ON THIS MACHINE");
                return;
            }

            const auto label = "Sample T" + std::to_string (track + 1) + " P" + std::to_string (step + 1);
            const auto steps = selectedSteps();
            processor.editProject (label, [&] (model::Project& p)
            {
                forEachStep (steps, [&] (int s) { session::setSampleLock (p, ref, track, s, slot); });
            });
        }
        else
        {
            if (refuseMachine (track, model::MachineType::Flex))
                return;

            processor.editProject ("Slot T" + std::to_string (track + 1),
                                   [&] (model::Project& p) { session::setTrackSlot (p, ref, track, slot); });
        }

        refreshProject();
        refreshSample();

        const auto& file = session::slotFile (project, currentListStreamed(), slot);

        if (file.empty() && ! isRecorderSlot (slot))
        {
            showMessage ("SLOT " + slotNumber (slot) + " EMPTY : LOAD");
            return;
        }

        showMessage ((step >= 0 ? "P" + juce::String (step + 1) + " " : juce::String()) + slotNumber (slot)
                     + (isRecorderSlot (slot) ? juce::String (" RECORDER") : " " + fileName (file)));
        playedKey = key;
        playedTrack = track;
        processor.getEngine().playNote (track, 0, 0, slot + 1);
    }

    void DecaTrackEditor::stepSlotPage (int delta)
    {
        const int size = listSize (currentListStreamed());
        const int pages = (size + slotPageSize() - 1) / slotPageSize();
        slotPage = (slotPage + delta + pages) % pages;
        const int first = slotPage * slotPageSize();
        showMessage ("SLOTS " + slotNumber (first) + "-" + slotNumber (juce::jmin (first + slotPageSize(), size) - 1));
    }

    // Mode SLOT : le pad joue le slot sur la piste, avec son son, sans changer le slot de la part.
    // Avec un pas sélectionné, il le verrouille aussi sur ce pas (un pas vide reçoit un trig).
    void DecaTrackEditor::pressSlotPad (int key)
    {
        const int slot = slotPage * slotPageSize() + key;
        const int track = selectedTrack;
        const bool streamed = currentListStreamed();

        if (slot >= listSize (streamed))
            return;

        if (model::isLiveMachine (sound (track).machine))
        {
            showMessage ("NO SAMPLE ON THIS MACHINE");
            return;
        }

        const auto file = session::slotFile (project, streamed, slot);

        if (file.empty() && ! isRecorderSlot (slot))
        {
            showMessage ("SLOT " + slotNumber (slot) + " EMPTY");
            return;
        }

        const int step = (noteRecord && playing) || ! recOn() ? -1 : lockStep; // en jouant : le pas joué

        if (step >= 0)
        {
            lockPadOnSteps (StepMode::SlotPads, slot);
            refreshSample();
        }

        showMessage ((step >= 0 ? "P" + juce::String (step + 1) + " " : juce::String()) + slotNumber (slot)
                     + (isRecorderSlot (slot) ? juce::String (" RECORDER") : " " + fileName (file)));
        playedKey = key;
        playedTrack = track;
        publishKeyboard(); // piste armée à jour avant la note
        processor.getEngine().playNote (track, 0, 0, slot + 1, render::KeyboardAction::Slot);
    }

    void DecaTrackEditor::slotPadLook (int key, ui::KeyLook& look, juce::String& label) const
    {
        const int slot = slotPage * slotPageSize() + key;
        const bool streamed = currentListStreamed();
        const bool inside = slot < listSize (streamed);
        const bool held = key == playedKey && playedTrack == selectedTrack;

        label = ! inside ? juce::String() : isRecorderSlot (slot) ? slotNumber (slot) : juce::String (slot + 1);
        look.dim = ! inside || (! isRecorderSlot (slot) && session::slotFile (project, streamed, slot).empty());

        if (inside && slot == currentSlot()) // le slot de la part, ou du pas sélectionné
        {
            look.light = ui::colours::accent;
            look.selected = true;
        }

        look.glow = held ? 1.0f : look.selected ? 0.7f : look.dim ? 0.0f : 0.3f;
    }

    void DecaTrackEditor::loadSlots (const juce::StringArray& files, int firstSlot, bool streamed)
    {
        std::vector<std::string> wanted;
        juce::String rexError;

        for (const auto& path : files)
        {
            auto file = juce::File (path).getFullPathName().toStdString(); // UTF-8, comme le projet

            if (session::isRexFile (file))
            {
                session::RexLoopInfo loop;
                std::string error = "REX loops load into Flex slots only";

                if (streamed || ! session::convertRexFile (file, loop, error))
                {
                    rexError = juce::String (error) + " : " + juce::File (path).getFileName();
                    continue;
                }

                wanted.push_back (loop.wavFile);
            }
            else if (juce::File (path).hasFileExtension ("wav;wave;aif;aiff;aifc"))
                wanted.push_back (std::move (file));
        }

        const int count = juce::jmin ((int) wanted.size(), kNumFlexSlots - juce::jmax (0, firstSlot));

        if (rexError.isNotEmpty())
            showMessage (rexError);

        if (firstSlot < 0 || count <= 0)
            return;

        processor.editProject ("Slot " + std::to_string (firstSlot + 1), [&] (model::Project& p)
        {
            for (int i = 0; i < count; ++i)
                session::setSlotFile (p, streamed, firstSlot + i, wanted[(size_t) i]);
        });

        refreshProject();
        refreshSample();
        showMessage (count == 1 ? slotNumber (firstSlot) + " <- " + fileName (wanted.front())
                                : juce::String (count) + " slots from " + slotNumber (firstSlot));
    }

    void DecaTrackEditor::chooseSlotFile()
    {
        const int slot = juce::jmax (0, currentSlot());
        const bool streamed = currentListStreamed();

        if (isRecorderSlot (slot))
        {
            showMessage (slotNumber (slot) + " : RECORDER, NO FILE");
            return;
        }

        openBrowser (slot, streamed);
    }

    void DecaTrackEditor::chooseSlotFileDialog()
    {
        const int slot = juce::jmax (0, currentSlot());
        const bool streamed = currentListStreamed();
        chooser = std::make_unique<juce::FileChooser> ("Sample for slot " + slotNumber (slot), juce::File(), kSlotPatterns);

        const auto chooserFlags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                           | juce::FileBrowserComponent::canSelectMultipleItems;

        juce::Component::SafePointer<DecaTrackEditor> safe (this);
        chooser->launchAsync (chooserFlags, [safe, slot, streamed] (const juce::FileChooser& fc)
        {
            if (safe == nullptr)
                return;

            juce::StringArray paths;

            for (const auto& f : fc.getResults())
                paths.add (f.getFullPathName());

            safe->loadSlots (paths, slot, streamed);
        });
    }

    void DecaTrackEditor::clearCurrentSlot()
    {
        const int slot = currentSlot();
        const bool streamed = currentListStreamed();

        if (! model::isValidFlexSlot (slot) || session::slotFile (project, streamed, slot).empty())
            return;

        processor.editProject ("Empty slot " + std::to_string (slot + 1),
                               [&] (model::Project& p) { session::setSlotFile (p, streamed, slot, {}); });
        refreshProject();
        refreshSample();
        showMessage ("SLOT " + slotNumber (slot) + " EMPTY");
    }

    void DecaTrackEditor::fillSlotScreen (ui::ScreenInfo& info) const
    {
        if (stepMode != StepMode::Slots)
            return;

        const bool streamed = currentListStreamed();

        for (int i = 0; i < slotPageSize() && slotPage * slotPageSize() + i < listSize (streamed); ++i)
        {
            const int slot = slotPage * slotPageSize() + i;

            if (isRecorderSlot (slot))
            {
                info.slotList.add (slotNumber (slot) + " recorder T" + juce::String (recorderOfSlot (slot) + 1));
                continue;
            }

            const auto& file = session::slotFile (project, streamed, slot);
            info.slotList.add (slotNumber (slot) + " "
                               + (file.empty() ? juce::String ("--")
                                               : juce::File::createFileWithoutCheckingPath (fileName (file)).getFileNameWithoutExtension()));
        }

        const int current = currentSlot() - slotPage * slotPageSize();
        info.slotCurrent = current >= 0 && current < slotPageSize() ? current : -1;
    }
}
