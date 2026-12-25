#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace decatrack::seq
{
    // Message MIDI à un échantillon du bloc (canaux 1..16, comme à l'écran).
    struct MidiEvent
    {
        int offset = 0;
        std::uint8_t status = 0; // 0x90 | (canal - 1) : note on ; 0x80 | (canal - 1) : note off
        std::uint8_t note = 0;
        std::uint8_t velocity = 0;

        bool isNoteOn() const noexcept { return (status & 0xF0) == 0x90; }
        int channel() const noexcept { return (status & 0x0F) + 1; }

        // Octets du message : 0xC0 (program change) et 0xD0 (aftertouch de canal) n'en ont que 2 ;
        // note est alors la donnee. Pitch bend (0xE0) : note = LSB, velocity = MSB.
        int length() const noexcept { return (status & 0xF0) == 0xC0 || (status & 0xF0) == 0xD0 ? 2 : 3; }

        bool operator== (const MidiEvent&) const = default;
    };

    // Sortie MIDI d'un bloc, à capacité fixe : reserve() hors du thread audio, puis clear() et
    // add() sur le thread audio, sans allocation. Au-delà de la capacité, les messages sont
    // comptés dans dropped() et perdus. Le plugin les recopiera dans son juce::MidiBuffer.
    class MidiEventBuffer
    {
    public:
        static constexpr std::size_t kDefaultCapacity = 4096;

        void reserve (std::size_t capacity = kDefaultCapacity)
        {
            events.clear();
            events.reserve (capacity);
        }

        void clear() noexcept { events.clear(); }

        void add (int offset, std::uint8_t status, int note, int velocity) noexcept
        {
            if (events.size() >= events.capacity())
            {
                ++droppedCount;
                return;
            }

            events.push_back ({ offset, status, static_cast<std::uint8_t> (note), static_cast<std::uint8_t> (velocity) });
        }

        void noteOn (int offset, int channel, int note, int velocity) noexcept
        {
            add (offset, static_cast<std::uint8_t> (0x90 | ((channel - 1) & 0x0F)), note, velocity);
        }

        void noteOff (int offset, int channel, int note) noexcept
        {
            add (offset, static_cast<std::uint8_t> (0x80 | ((channel - 1) & 0x0F)), note, 0);
        }

        // Machine MIDI : controleur, changement de programme, aftertouch de canal, pitch bend (7 bits de
        // poids fort, octet de poids faible a 0).
        void controlChange (int offset, int channel, int controller, int value) noexcept
        {
            add (offset, static_cast<std::uint8_t> (0xB0 | ((channel - 1) & 0x0F)), controller, value);
        }

        void programChange (int offset, int channel, int program) noexcept
        {
            add (offset, static_cast<std::uint8_t> (0xC0 | ((channel - 1) & 0x0F)), program, 0);
        }

        void channelPressure (int offset, int channel, int pressure) noexcept
        {
            add (offset, static_cast<std::uint8_t> (0xD0 | ((channel - 1) & 0x0F)), pressure, 0);
        }

        void pitchBend (int offset, int channel, int msb) noexcept
        {
            add (offset, static_cast<std::uint8_t> (0xE0 | ((channel - 1) & 0x0F)), 0, msb);
        }

        std::size_t size() const noexcept { return events.size(); }
        bool empty() const noexcept { return events.empty(); }
        const MidiEvent& operator[] (std::size_t index) const noexcept { return events[index]; }
        const MidiEvent* begin() const noexcept { return events.data(); }
        const MidiEvent* end() const noexcept { return events.data() + events.size(); }
        std::uint64_t dropped() const noexcept { return droppedCount; }

    private:
        std::vector<MidiEvent> events; // push_back sous la capacité réservée : jamais de réallocation
        std::uint64_t droppedCount = 0;
    };
}
