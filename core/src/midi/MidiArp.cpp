#include <decatrack/core/midi/MidiMachine.h>

#include <algorithm>
#include <cmath>

// Machine MIDI : arpégiateur (ordre des notes, octaves, pas actifs, gamme, legato).
namespace decatrack::midi
{
    std::uint32_t MidiMachine::nextRandom (Track& tr) noexcept
    {
        auto x = tr.rng;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        tr.rng = x;
        return x;
    }

    void MidiMachine::shuffle (Track& tr) noexcept
    {
        auto& a = tr.arp;

        for (int i = a.orderLen - 1; i > 0; --i)
            std::swap (a.order[static_cast<std::size_t> (i)], a.order[nextRandom (tr) % static_cast<std::uint32_t> (i + 1)]);
    }

    int MidiMachine::nextArpNote (Track& tr) noexcept
    {
        auto& a = tr.arp;

        if (a.mode == model::ArpModeType::Random)
        {
            const int index = static_cast<int> (nextRandom (tr) % static_cast<std::uint32_t> (a.numBase));
            const int octave = static_cast<int> (nextRandom (tr) % static_cast<std::uint32_t> (a.range));
            return a.base[static_cast<std::size_t> (index)] + 12 * octave;
        }

        const int note = a.order[static_cast<std::size_t> (a.pos)] + 12 * a.octave;

        if (++a.pos >= a.orderLen)
        {
            a.pos = 0;
            a.octave = (a.octave + 1) % a.range;

            if (a.mode == model::ArpModeType::Shuffle)
                shuffle (tr);
        }

        return note;
    }

    void MidiMachine::startArp (Track& tr, std::int64_t clock, double samplesPerStep, const MidiSettings& s, const int* chord, int n,
                                int velocity) noexcept
    {
        auto& a = tr.arp;
        a = Arp {};
        a.active = true;
        a.start = a.nextAt = clock;
        a.period = std::max (1.0, samplesPerStep / 6.0 * s.speed);
        a.noteLenSamples = std::max<std::int64_t> (1, std::llround (samplesPerStep / 6.0 * s.noteLen));
        a.endAt = s.infinite ? kNever : clock + std::max<std::int64_t> (1, std::llround (s.lenSteps * samplesPerStep));
        a.channel = s.channel;
        a.velocity = velocity;
        a.legato = s.legato;
        a.mode = s.mode;
        a.range = s.range;
        a.transpose = s.transpose;
        a.length = s.arpLength;
        a.scale = s.scale;
        a.root = s.root;
        a.mask = s.mask;
        a.stepOffsets = s.stepOffsets;
        a.numBase = n;

        for (int i = 0; i < n; ++i)
            a.base[static_cast<std::size_t> (i)] = chord[i];

        std::array<int, 4> sorted = a.base;
        std::sort (sorted.begin(), sorted.begin() + n);

        switch (s.mode)
        {
            case model::ArpModeType::Up:
                for (int i = 0; i < n; ++i)
                    a.order[static_cast<std::size_t> (i)] = sorted[static_cast<std::size_t> (i)];
                a.orderLen = n;
                break;
            case model::ArpModeType::Down:
                for (int i = 0; i < n; ++i)
                    a.order[static_cast<std::size_t> (i)] = sorted[static_cast<std::size_t> (n - 1 - i)];
                a.orderLen = n;
                break;
            case model::ArpModeType::Cycle:
                for (int i = 0; i < n; ++i)
                    a.order[static_cast<std::size_t> (i)] = sorted[static_cast<std::size_t> (i)];
                a.orderLen = n;

                for (int i = n - 2; i >= 1; --i)
                    a.order[static_cast<std::size_t> (a.orderLen++)] = sorted[static_cast<std::size_t> (i)];
                break;
            default: // TRUE, SHFL (melange ci-dessous), RANDOM (tire dans base)
                for (int i = 0; i < n; ++i)
                    a.order[static_cast<std::size_t> (i)] = a.base[static_cast<std::size_t> (i)];
                a.orderLen = n;
                break;
        }

        if (s.mode == model::ArpModeType::Shuffle)
            shuffle (tr);
    }

    void MidiMachine::arpTick (Track& tr, std::int64_t t, seq::MidiEventBuffer& out) noexcept
    {
        auto& a = tr.arp;
        const int step = a.count % a.length;
        ++a.count;
        a.nextAt = a.start + std::llround (static_cast<double> (a.count) * a.period);

        if ((a.mask >> step & 1u) == 0 || a.velocity <= 0) // pas desactive : silence
            return;

        const int pitch = snapToScale (nextArpNote (tr) + a.stepOffsets[static_cast<std::size_t> (step)] + a.transpose, a.scale, a.root);

        if (! a.legato)
            for (auto& h : tr.held)
                noteOff (h, t, out);

        out.noteOn (offsetOf (t), a.channel, pitch, a.velocity);

        if (a.legato) // l'ancienne note finit apres la nouvelle
            for (auto& h : tr.held)
                if (h.on && ! (h.note == pitch && h.channel == a.channel))
                    noteOff (h, t, out);
                else if (h.on)
                    h.on = false; // meme note : relancee, pas coupee

        const auto offAt = a.legato ? kNever : t + a.noteLenSamples;

        for (auto& h : tr.held)
            if (! h.on)
            {
                h = { true, a.channel, pitch, offAt };
                return;
            }

        out.noteOff (offsetOf (t), a.channel, pitch);
    }
}
