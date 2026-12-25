#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <sstream>
#include <string>

namespace decatrack::control
{
    // Notes MIDI de REC1, REC2 et REC3 : logique pure, sans JUCE. REC1 lance
    // l'enregistrement de la piste choisie, REC2 le termine, REC3 vide le recorder ou le looper.
    inline constexpr int kNumRecTargets = 3;

    struct MidiNote
    {
        int channel = 1; // 1..16
        int number = 0;  // 0..127

        bool operator== (const MidiNote&) const = default;
    };

    constexpr bool isValidNote (const MidiNote& n) noexcept
    {
        return n.channel >= 1 && n.channel <= 16 && n.number >= 0 && n.number <= 127;
    }

    struct NoteEvent
    {
        MidiNote note;
        bool on = true; // false : relâchée (note off, ou note on de vélocité 0)
    };

    // Octets d'un message MIDI -> note jouée ou relâchée, ou rien. Sans allocation (thread audio).
    inline std::optional<NoteEvent> parseNoteEvent (const std::uint8_t* data, int size) noexcept
    {
        if (data == nullptr || size != 3 || data[1] > 127 || data[2] > 127)
            return std::nullopt;

        const int type = data[0] & 0xf0;

        if (type != 0x80 && type != 0x90)
            return std::nullopt;

        return NoteEvent { { (data[0] & 0x0f) + 1, data[1] }, type == 0x90 && data[2] > 0 };
    }

    // Quelle note pilote quelle touche REC : une note ne sert qu'à une touche, une touche n'a qu'une note.
    class RecNoteMap
    {
    public:
        std::optional<MidiNote> noteOf (int target) const noexcept
        {
            return isTarget (target) ? notes[static_cast<std::size_t> (target)] : std::nullopt;
        }

        std::optional<int> targetOf (const MidiNote& note) const noexcept
        {
            for (int t = 0; t < kNumRecTargets; ++t)
                if (notes[static_cast<std::size_t> (t)] == note)
                    return t;

            return std::nullopt;
        }

        void assign (int target, const MidiNote& note) noexcept
        {
            if (! isTarget (target) || ! isValidNote (note))
                return;

            if (const auto other = targetOf (note))
                notes[static_cast<std::size_t> (*other)].reset();

            notes[static_cast<std::size_t> (target)] = note;
        }

        void forget (int target) noexcept
        {
            if (isTarget (target))
                notes[static_cast<std::size_t> (target)].reset();
        }

        // Apprentissage : la prochaine note jouée est attribuée à target.
        void startLearning (int target) noexcept
        {
            if (isTarget (target))
                learning = target;
        }

        void stopLearning() noexcept { learning.reset(); }
        std::optional<int> learningTarget() const noexcept { return learning; }

        struct Result
        {
            int target = 0;
            bool on = true;
            bool learned = false;
        };

        // Une note reçue. nullopt : note non attribuée. En apprentissage, seule une note jouée compte.
        std::optional<Result> receive (const NoteEvent& event) noexcept
        {
            if (! isValidNote (event.note))
                return std::nullopt;

            bool wasLearning = false;

            if (learning && event.on)
            {
                assign (*learning, event.note);
                learning.reset();
                wasLearning = true;
            }

            const auto target = targetOf (event.note);

            if (! target)
                return std::nullopt;

            return Result { *target, event.on, wasLearning };
        }

        // Texte « touche canal note » par ligne, pour le fichier de réglages.
        std::string serialise() const
        {
            std::ostringstream out;

            for (int t = 0; t < kNumRecTargets; ++t)
                if (const auto& n = notes[static_cast<std::size_t> (t)])
                    out << t << ' ' << n->channel << ' ' << n->number << '\n';

            return out.str();
        }

        // Remplace les attributions ; les lignes invalides sont ignorées.
        void restore (const std::string& text)
        {
            notes = {};
            std::istringstream in (text);
            int target = 0;
            MidiNote note;

            while (in >> target >> note.channel >> note.number)
                assign (target, note);
        }

    private:
        static constexpr bool isTarget (int target) noexcept { return target >= 0 && target < kNumRecTargets; }

        std::array<std::optional<MidiNote>, kNumRecTargets> notes {};
        std::optional<int> learning;
    };
}
