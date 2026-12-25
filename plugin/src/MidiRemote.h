#pragma once

#include <decatrack/core/control/MidiLearn.h>
#include <decatrack/core/control/RecShortcuts.h>
#include <decatrack/core/rt/SpscFifo.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_data_structures/juce_data_structures.h>

#include <array>
#include <atomic>
#include <functional>
#include <memory>
#include <optional>

namespace decatrack
{
    // MIDI learn du crossfader et des encodeurs, et des notes de REC1..3. Le thread audio ne fait que
    // copier les CC et les notes reçus dans des files (capture) ; tout le reste se passe sur le thread
    // message : attribution, valeur du crossfader rendue au processor, valeurs des encodeurs que l'éditeur
    // vient chercher, touches REC rendues au processor.
    //
    // Les attributions sont un réglage de la machine, pas du projet : elles sont gardées dans
    // DecaTrack-midi.settings (données de l'utilisateur), communes à toutes les instances.
    class MidiRemote
    {
    public:
        MidiRemote();

        void capture (const juce::MidiBuffer& midi) noexcept; // thread audio

        // Thread audio : cette note est celle d'une touche REC, le moteur ne doit pas la jouer.
        bool isReservedNote (const std::uint8_t* data, int size) const noexcept;

        // Thread message : traite les CC reçus. crossfader est appelé pour chacun de ceux qui le pilotent.
        void dispatch (const std::function<void (float)>& crossfader);

        // Thread message : notes reçues. recKey (touche 0..2, vrai si la note est jouée, faux si relâchée).
        void dispatchNotes (const std::function<void (int, bool)>& recKey);

        void startLearning (int target) noexcept { map.startLearning (target); }
        void stopLearning() noexcept { map.stopLearning(); }
        std::optional<int> learningTarget() const noexcept { return map.learningTarget(); }
        std::optional<control::MidiControl> controlOf (int target) const noexcept { return map.controlOf (target); }
        void forget (int target);

        // Notes de REC1..3 (0..2).
        void startLearningRec (int key) noexcept;
        void stopLearningRec() noexcept;
        std::optional<int> learningRec() const noexcept { return recNotes.learningTarget(); }
        std::optional<control::MidiNote> recNoteOf (int key) const noexcept { return recNotes.noteOf (key); }
        void forgetRec (int key);
        std::optional<int> takeLearnedRec() noexcept; // touche REC dont la note vient d'être apprise

        // Dernière valeur reçue pour l'encodeur depuis le dernier appel (0 MASTER, 1 LEVEL, 2..7 A..F).
        std::optional<float> takeKnob (int knob) noexcept;
        std::optional<int> takeLearned() noexcept; // cible qui vient d'être apprise

    private:
        void save();
        void publishReserved() noexcept;

        static constexpr int kNoNote = -1;

        rt::SpscFifo<control::ControlChange> incoming { 1024 };
        rt::SpscFifo<control::NoteEvent> incomingNotes { 256 };
        control::MidiLearnMap map;
        control::RecNoteMap recNotes;
        std::array<std::optional<float>, control::kNumKnobTargets> knobs {};
        std::optional<int> learned;
        std::optional<int> learnedRec;
        std::unique_ptr<juce::PropertiesFile> settings;

        // Lus par le thread audio : canal * 128 + note, ou kNoNote ; apprentissage en cours.
        std::array<std::atomic<int>, control::kNumRecTargets> reserved {};
        std::atomic<bool> learningNote { false };
    };
}
