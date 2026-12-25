#include "MidiRemote.h"

#include <utility>

namespace decatrack
{
    namespace
    {
        constexpr const char* kKey = "midiLearn";
        constexpr const char* kRecKey = "recNotes";

        juce::PropertiesFile::Options settingsOptions()
        {
            juce::PropertiesFile::Options options;
            options.applicationName = "DecaTrack-midi";
            options.filenameSuffix = ".settings";
            options.folderName = "DecaTrack";
            options.osxLibrarySubFolder = "Application Support";
            options.millisecondsBeforeSaving = -1; // enregistré à la demande
            return options;
        }
    }

    MidiRemote::MidiRemote()
        : settings (std::make_unique<juce::PropertiesFile> (settingsOptions()))
    {
        map.restore (settings->getValue (kKey).toStdString());
        recNotes.restore (settings->getValue (kRecKey).toStdString());

        for (auto& r : reserved)
            r.store (kNoNote);

        publishReserved();
    }

    void MidiRemote::capture (const juce::MidiBuffer& midi) noexcept
    {
        for (const auto metadata : midi)
        {
            if (const auto change = control::parseControlChange (metadata.data, metadata.numBytes))
            {
                incoming.tryPush (*change); // file pleine : la suite du geste corrigera la valeur
                continue;
            }

            // Notes : seulement celles d'une touche REC (ou toutes, pendant l'apprentissage d'une note).
            if (const auto note = control::parseNoteEvent (metadata.data, metadata.numBytes))
                if (learningNote.load (std::memory_order_relaxed) || isReservedNote (metadata.data, metadata.numBytes))
                    incomingNotes.tryPush (*note);
        }
    }

    bool MidiRemote::isReservedNote (const std::uint8_t* data, int size) const noexcept
    {
        const auto note = control::parseNoteEvent (data, size);

        if (! note)
            return false;

        const int key = note->note.channel * 128 + note->note.number;

        for (const auto& r : reserved)
            if (r.load (std::memory_order_relaxed) == key)
                return true;

        return false;
    }

    void MidiRemote::publishReserved() noexcept
    {
        for (int k = 0; k < control::kNumRecTargets; ++k)
        {
            const auto note = recNotes.noteOf (k);
            reserved[static_cast<std::size_t> (k)].store (note ? note->channel * 128 + note->number : kNoNote,
                                                          std::memory_order_relaxed);
        }
    }

    void MidiRemote::dispatchNotes (const std::function<void (int, bool)>& recKey)
    {
        control::NoteEvent event;

        while (incomingNotes.tryPop (event))
        {
            const auto result = recNotes.receive (event);

            if (! result)
                continue;

            if (result->learned)
            {
                learnedRec = result->target;
                learningNote.store (false, std::memory_order_relaxed);
                publishReserved();
                save();
                continue; // la note qui apprend ne joue pas la touche
            }

            recKey (result->target, result->on);
        }
    }

    void MidiRemote::startLearningRec (int key) noexcept
    {
        recNotes.startLearning (key);
        learningNote.store (recNotes.learningTarget().has_value(), std::memory_order_relaxed);
    }

    void MidiRemote::stopLearningRec() noexcept
    {
        recNotes.stopLearning();
        learningNote.store (false, std::memory_order_relaxed);
    }

    void MidiRemote::forgetRec (int key)
    {
        recNotes.forget (key);
        publishReserved();
        save();
    }

    std::optional<int> MidiRemote::takeLearnedRec() noexcept
    {
        return std::exchange (learnedRec, std::nullopt);
    }

    void MidiRemote::dispatch (const std::function<void (float)>& crossfader)
    {
        control::ControlChange change;

        while (incoming.tryPop (change))
        {
            const auto result = map.receive (change.control, change.value);

            if (! result)
                continue;

            if (result->learned)
            {
                learned = result->target;
                save();
            }

            if (result->target == control::kCrossfaderTarget)
                crossfader (result->value);
            else
                knobs[static_cast<std::size_t> (result->target - control::knobTarget (0))] = result->value;
        }
    }

    void MidiRemote::forget (int target)
    {
        map.forget (target);
        save();
    }

    std::optional<float> MidiRemote::takeKnob (int knob) noexcept
    {
        if (knob < 0 || knob >= control::kNumKnobTargets)
            return std::nullopt;

        return std::exchange (knobs[static_cast<std::size_t> (knob)], std::nullopt);
    }

    std::optional<int> MidiRemote::takeLearned() noexcept
    {
        return std::exchange (learned, std::nullopt);
    }

    void MidiRemote::save()
    {
        settings->setValue (kKey, juce::String (map.serialise()));
        settings->setValue (kRecKey, juce::String (recNotes.serialise()));

        if (! settings->saveIfNeeded())
            juce::Logger::writeToLog ("HEXADECA : reglages MIDI non enregistres.");
    }
}
