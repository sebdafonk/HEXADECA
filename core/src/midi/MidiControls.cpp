#include <decatrack/core/midi/MidiMachine.h>

#include <algorithm>
#include <cmath>

// Machine MIDI : controles (pitch bend, aftertouch, CC1..CC10), bank et programme.
namespace decatrack::midi
{
    void MidiMachine::setControls (int track, const MidiSettings& s) noexcept
    {
        auto& tr = tracks[static_cast<std::size_t> (track)];
        tr.channel = s.channel;
        tr.base = s.ctrl;
        tr.ccNumbers = s.ccNumbers;
    }

    void MidiMachine::observePart (int track, const MidiSettings& part) noexcept
    {
        auto& tr = tracks[static_cast<std::size_t> (track)];
        tr.channel = part.channel;
        tr.ccNumbers = part.ccNumbers;

        for (std::size_t i = 0; i < tr.base.size(); ++i)
            if (part.ctrl[i] != tr.partSeen[i])
            {
                tr.partSeen[i] = part.ctrl[i];
                tr.base[i] = part.ctrl[i];
            }
    }

    void MidiMachine::modulate (int track, const std::array<double, model::kNumMidiCtrls>& offsets) noexcept
    {
        tracks[static_cast<std::size_t> (track)].mod = offsets;
    }

    void MidiMachine::sendControls (int track, std::int64_t clock, seq::MidiEventBuffer& out) noexcept
    {
        auto& tr = tracks[static_cast<std::size_t> (track)];

        if (tr.channel < 1)
            return;

        for (int i = 0; i < model::kNumMidiCtrls; ++i)
        {
            const auto k = static_cast<std::size_t> (i);

            if (tr.base[k] < 0)
            {
                tr.sent[k] = -2; // coupe : la reprise renverra la valeur
                continue;
            }

            const int value = std::clamp (static_cast<int> (std::lround (tr.base[k] + tr.mod[k])), 0, 127);

            if (value == tr.sent[k])
                continue;

            tr.sent[k] = value;
            const int offset = offsetOf (clock);

            if (i == 0)
                out.pitchBend (offset, tr.channel, value);
            else if (i == 1)
                out.channelPressure (offset, tr.channel, value);
            else
                out.controlChange (offset, tr.channel, tr.ccNumbers[static_cast<std::size_t> (i - 2)], value);
        }
    }

    void MidiMachine::setup (int track, std::int64_t clock, int key, int channel, int bank, int subBank, int program,
                             seq::MidiEventBuffer& out) noexcept
    {
        auto& tr = tracks[static_cast<std::size_t> (track)];

        if (tr.setupKey == key && tr.setupChannel == channel)
            return;

        tr.setupKey = key;
        tr.setupChannel = channel;

        if (channel < 1)
            return;

        const int offset = offsetOf (clock);

        if (bank >= 0)
            out.controlChange (offset, channel, 0, bank);

        if (subBank >= 0)
            out.controlChange (offset, channel, 32, subBank);

        if (program >= 0)
            out.programChange (offset, channel, program);
    }

    void MidiMachine::resetSent() noexcept
    {
        for (auto& tr : tracks)
        {
            tr.sent.fill (-2);
            tr.partSeen.fill (-2);
            tr.setupKey = -1;
        }
    }
}
