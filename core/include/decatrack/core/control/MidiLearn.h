#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <sstream>
#include <string>

namespace decatrack::control
{
    // MIDI learn : quel contrôleur continu (canal, CC) pilote quel réglage de la façade. Logique
    // pure, sans JUCE, utilisée par un seul thread (celui de l'interface).

    // Réglages pilotables : le crossfader, puis les encodeurs de la façade dans leur ordre
    // (MASTER, LEVEL, A..F).
    inline constexpr int kCrossfaderTarget = 0;
    inline constexpr int kNumKnobTargets = 8;
    inline constexpr int kNumMidiTargets = 1 + kNumKnobTargets;

    constexpr int knobTarget (int knob) noexcept { return 1 + knob; }

    struct MidiControl
    {
        int channel = 1; // 1..16
        int number = 0;  // contrôleur 0..119 (120..127 : messages de mode, jamais appris)

        bool operator== (const MidiControl&) const = default;
    };

    constexpr bool isLearnable (const MidiControl& c) noexcept
    {
        return c.channel >= 1 && c.channel <= 16 && c.number >= 0 && c.number < 120;
    }

    struct ControlChange
    {
        MidiControl control;
        int value = 0; // 0..127
    };

    // Octets d'un message MIDI -> changement de contrôleur, ou rien. Sans allocation (thread audio).
    inline std::optional<ControlChange> parseControlChange (const std::uint8_t* data, int size) noexcept
    {
        if (data == nullptr || size != 3 || (data[0] & 0xf0) != 0xb0 || data[1] > 127 || data[2] > 127)
            return std::nullopt;

        return ControlChange { { (data[0] & 0x0f) + 1, data[1] }, data[2] };
    }

    // Valeur 0..127 -> position 0..1 du réglage. 64 donne exactement le milieu (balance, pan).
    constexpr float unitFromValue (int value) noexcept
    {
        const int v = value < 0 ? 0 : (value > 127 ? 127 : value);
        return v <= 64 ? static_cast<float> (v) / 128.0f : 0.5f + static_cast<float> (v - 64) / 126.0f;
    }

    class MidiLearnMap
    {
    public:
        std::optional<MidiControl> controlOf (int target) const noexcept
        {
            return isTarget (target) ? controls[static_cast<std::size_t> (target)] : std::nullopt;
        }

        std::optional<int> targetOf (const MidiControl& control) const noexcept
        {
            for (int t = 0; t < kNumMidiTargets; ++t)
                if (controls[static_cast<std::size_t> (t)] == control)
                    return t;

            return std::nullopt;
        }

        // Un contrôleur ne pilote qu'un réglage, un réglage n'a qu'un contrôleur.
        void assign (int target, const MidiControl& control) noexcept
        {
            if (! isTarget (target) || ! isLearnable (control))
                return;

            if (const auto other = targetOf (control))
                controls[static_cast<std::size_t> (*other)].reset();

            controls[static_cast<std::size_t> (target)] = control;
        }

        void forget (int target) noexcept
        {
            if (isTarget (target))
                controls[static_cast<std::size_t> (target)].reset();
        }

        // Apprentissage : le prochain CC reçu est attribué à target.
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
            float value = 0.0f; // 0..1
            bool learned = false;
        };

        // Un CC reçu (value 0..127). nullopt : contrôleur non attribué.
        std::optional<Result> receive (const MidiControl& control, int value) noexcept
        {
            if (! isLearnable (control))
                return std::nullopt;

            const bool wasLearning = learning.has_value();

            if (wasLearning)
            {
                assign (*learning, control);
                learning.reset();
            }

            const auto target = targetOf (control);

            if (! target)
                return std::nullopt;

            return Result { *target, unitFromValue (value), wasLearning };
        }

        // Texte « cible canal cc » par ligne, pour le fichier de réglages.
        std::string serialise() const
        {
            std::ostringstream out;

            for (int t = 0; t < kNumMidiTargets; ++t)
                if (const auto& c = controls[static_cast<std::size_t> (t)])
                    out << t << ' ' << c->channel << ' ' << c->number << '\n';

            return out.str();
        }

        // Remplace les attributions ; les lignes invalides sont ignorées.
        void restore (const std::string& text)
        {
            controls = {};
            std::istringstream in (text);
            int target = 0;
            MidiControl control;

            while (in >> target >> control.channel >> control.number)
                assign (target, control);
        }

    private:
        static constexpr bool isTarget (int target) noexcept { return target >= 0 && target < kNumMidiTargets; }

        std::array<std::optional<MidiControl>, kNumMidiTargets> controls {};
        std::optional<int> learning;
    };
}
