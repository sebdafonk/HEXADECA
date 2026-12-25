#include <decatrack/core/midi/MidiMachine.h>

#include <algorithm>
#include <cmath>

namespace decatrack::midi
{
    void MidiMachine::reset() noexcept
    {
        for (std::size_t t = 0; t < tracks.size(); ++t)
        {
            tracks[t] = Track {};
            tracks[t].rng += static_cast<std::uint32_t> (t) * 7919u;
            tracks[t].base.fill (-1);
            tracks[t].partSeen.fill (-2);
            tracks[t].sent.fill (-2);
            tracks[t].ccNumbers = { 16, 17, 18, 19, 20, 21, 22, 23, 24, 25 };
        }

        blockStart = 0;
    }

    int MidiMachine::offsetOf (std::int64_t t) const noexcept
    {
        return static_cast<int> (std::max<std::int64_t> (0, t - blockStart));
    }

    bool MidiMachine::isActive (int track) const noexcept
    {
        const auto& tr = tracks[static_cast<std::size_t> (track)];

        if (tr.arp.active)
            return true;

        for (const auto& h : tr.held)
            if (h.on)
                return true;

        return false;
    }

    void MidiMachine::noteOn (Track& tr, std::int64_t t, int channel, int note, int velocity, std::int64_t offAt,
                              seq::MidiEventBuffer& out) noexcept
    {
        out.noteOn (offsetOf (t), channel, note, velocity);

        for (auto& h : tr.held)
            if (! h.on)
            {
                h = { true, channel, note, offAt };
                return;
            }

        out.noteOff (offsetOf (t), channel, note); // plus de place : la note ne dure pas
    }

    void MidiMachine::noteOff (Held& h, std::int64_t t, seq::MidiEventBuffer& out) noexcept
    {
        if (h.on)
            out.noteOff (offsetOf (t), h.channel, h.note);

        h.on = false;
    }

    void MidiMachine::runUntil (std::int64_t clock, seq::MidiEventBuffer& out) noexcept
    {
        for (;;)
        {
            std::int64_t best = kNever;
            int bestTrack = -1, bestKind = 0, bestIndex = 0; // 0 : fin de note, 1 : fin d'arpegio, 2 : note arpegiee

            for (int t = 0; t < kNumTracks; ++t)
            {
                const auto& tr = tracks[static_cast<std::size_t> (t)];

                for (int i = 0; i < kMaxHeld; ++i)
                {
                    const auto& h = tr.held[static_cast<std::size_t> (i)];

                    if (h.on && h.offAt <= clock && h.offAt < best)
                        best = h.offAt, bestTrack = t, bestKind = 0, bestIndex = i;
                }

                if (tr.arp.active && tr.arp.endAt <= clock && tr.arp.endAt < best)
                    best = tr.arp.endAt, bestTrack = t, bestKind = 1;

                if (tr.arp.active && tr.arp.nextAt <= clock && tr.arp.nextAt < best)
                    best = tr.arp.nextAt, bestTrack = t, bestKind = 2;
            }

            if (bestTrack < 0)
                return;

            auto& tr = tracks[static_cast<std::size_t> (bestTrack)];

            if (bestKind == 0)
                noteOff (tr.held[static_cast<std::size_t> (bestIndex)], best, out);
            else if (bestKind == 1)
            {
                for (auto& h : tr.held)
                    noteOff (h, best, out);

                tr.arp.active = false;
            }
            else
                arpTick (tr, best, out);
        }
    }

    void MidiMachine::trig (int track, std::int64_t clock, double samplesPerStep, const MidiSettings& s, int velocity,
                            seq::MidiEventBuffer& out) noexcept
    {
        auto& tr = tracks[static_cast<std::size_t> (track)];
        setControls (track, s);
        tr.channel = s.channel;

        if (s.channel < 1)
        {
            stopTrack (track, clock, out);
            return;
        }

        sendControls (track, clock, out); // le pitch bend et les CC avant la note

        int chord[4];
        int n = 0;
        chord[n++] = s.note;

        for (const int offset : s.offsets)
            if (offset != 0)
                chord[n++] = std::clamp (s.note + offset, 0, 127);

        const bool arp = s.mode != model::ArpModeType::Off;
        tr.arp.active = false;

        if (! s.legato)
            for (auto& h : tr.held)
                noteOff (h, clock, out);

        if (velocity <= 0)
        {
            for (auto& h : tr.held)
                noteOff (h, clock, out);

            return;
        }

        if (arp)
        {
            startArp (tr, clock, samplesPerStep, s, chord, n, velocity);
            runUntil (clock, out);
            return;
        }

        const auto offAt = s.infinite ? kNever : clock + std::max<std::int64_t> (1, std::llround (s.lenSteps * samplesPerStep));
        std::array<int, 4> played {};
        std::array<Held, kMaxHeld> before = tr.held;

        if (s.legato)
            for (auto& h : tr.held)
                h.on = false; // les anciennes notes sont dans before

        for (int i = 0; i < n; ++i)
        {
            played[static_cast<std::size_t> (i)] = snapToScale (chord[i] + s.transpose, s.scale, s.root);
            noteOn (tr, clock, s.channel, played[static_cast<std::size_t> (i)], velocity, offAt, out);
        }

        if (s.legato)
            for (auto& h : before)
            {
                if (! h.on)
                    continue;

                bool again = false;

                for (int i = 0; i < n; ++i)
                    again = again || (h.channel == s.channel && h.note == played[static_cast<std::size_t> (i)]);

                if (! again)
                    noteOff (h, clock, out);
            }
    }

    void MidiMachine::stopTrack (int track, std::int64_t clock, seq::MidiEventBuffer& out) noexcept
    {
        auto& tr = tracks[static_cast<std::size_t> (track)];

        for (auto& h : tr.held)
            noteOff (h, clock, out);

        tr.arp.active = false;
    }

    void MidiMachine::stopAll (std::int64_t clock, seq::MidiEventBuffer& out) noexcept
    {
        for (int t = 0; t < kNumTracks; ++t)
            stopTrack (t, clock, out);
    }
}
