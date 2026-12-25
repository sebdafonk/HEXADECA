#include <decatrack/core/midi/MidiFile.h>

#include <algorithm>
#include <cmath>
#include <string_view>

namespace decatrack::midifile
{
    namespace
    {
        using Bytes = std::vector<std::uint8_t>;

        struct Event
        {
            std::int64_t tick = 0;
            int order = 0; // à un même instant : noms (0), tempo (1), note off (2), note on (3)
            Bytes data;
        };

        void putBigEndian (Bytes& out, std::uint32_t value, int bytes)
        {
            for (int shift = (bytes - 1) * 8; shift >= 0; shift -= 8)
                out.push_back (static_cast<std::uint8_t> (value >> shift));
        }

        void putVariable (Bytes& out, std::uint32_t value) // « variable length quantity »
        {
            std::uint8_t groups[5];
            int count = 0;

            do
            {
                groups[count++] = static_cast<std::uint8_t> (value & 0x7Fu);
                value >>= 7;
            }
            while (value != 0);

            while (--count >= 0)
                out.push_back (static_cast<std::uint8_t> (groups[count] | (count > 0 ? 0x80u : 0u)));
        }

        Event meta (std::int64_t tick, int order, std::uint8_t type, const Bytes& data)
        {
            Event event { tick, order, { 0xFF, type } };
            putVariable (event.data, static_cast<std::uint32_t> (data.size()));
            event.data.insert (event.data.end(), data.begin(), data.end());
            return event;
        }

        Event trackName (std::string_view name) { return meta (0, 0, 0x03, Bytes (name.begin(), name.end())); }

        void addTempos (std::vector<Event>& events, const Sequence& sequence)
        {
            events.push_back (meta (0, 1, 0x58, { 4, 2, 24, 8 })); // 4/4

            for (const auto& point : sequence.tempos)
            {
                Bytes micros;
                putBigEndian (micros, static_cast<std::uint32_t> (std::llround (60.0e6 / std::max (point.bpm, 1.0))), 3);
                events.push_back (meta (point.tick, 1, 0x51, micros));
            }
        }

        void addNotes (std::vector<Event>& events, const Track& track)
        {
            const auto channel = static_cast<std::uint8_t> (std::clamp (track.channel, 1, 16) - 1);

            for (const auto& note : track.notes)
            {
                const auto key = static_cast<std::uint8_t> (std::clamp (note.note, 0, 127));
                const auto velocity = static_cast<std::uint8_t> (std::clamp (note.velocity, 1, 127));
                events.push_back ({ note.start, 3, { static_cast<std::uint8_t> (0x90 | channel), key, velocity } });
                events.push_back ({ note.start + std::max<std::int64_t> (1, note.length), 2,
                                    { static_cast<std::uint8_t> (0x80 | channel), key, 0 } });
            }
        }

        void appendChunk (Bytes& file, std::vector<Event>& events, std::int64_t length)
        {
            std::stable_sort (events.begin(), events.end(), [] (const Event& a, const Event& b)
            {
                return a.tick != b.tick ? a.tick < b.tick : a.order < b.order;
            });

            Bytes body;
            std::int64_t now = 0;

            for (const auto& event : events)
            {
                putVariable (body, static_cast<std::uint32_t> (event.tick - now));
                body.insert (body.end(), event.data.begin(), event.data.end());
                now = event.tick;
            }

            // Fin de piste à la longueur du pattern : le clip du DAW boucle juste.
            putVariable (body, static_cast<std::uint32_t> (std::max<std::int64_t> (0, length - now)));
            body.insert (body.end(), { 0xFF, 0x2F, 0x00 });

            file.insert (file.end(), { 'M', 'T', 'r', 'k' });
            putBigEndian (file, static_cast<std::uint32_t> (body.size()), 4);
            file.insert (file.end(), body.begin(), body.end());
        }
    }

    int Sequence::numNotes() const noexcept
    {
        int count = 0;

        for (const auto& track : tracks)
            count += static_cast<int> (track.notes.size());

        return count;
    }

    std::vector<std::uint8_t> writeMidiFile (const Sequence& sequence, bool singleTrack)
    {
        Bytes file { 'M', 'T', 'h', 'd' };
        putBigEndian (file, 6, 4);
        putBigEndian (file, singleTrack ? 0u : 1u, 2);
        putBigEndian (file, singleTrack ? 1u : static_cast<std::uint32_t> (sequence.tracks.size() + 1), 2);
        putBigEndian (file, static_cast<std::uint32_t> (kTicksPerQuarter), 2);

        std::vector<Event> events;
        events.push_back (trackName (sequence.name));
        addTempos (events, sequence);

        if (singleTrack)
        {
            for (const auto& track : sequence.tracks)
                addNotes (events, track);

            appendChunk (file, events, sequence.length);
            return file;
        }

        appendChunk (file, events, sequence.length);

        for (const auto& track : sequence.tracks)
        {
            events.clear();
            events.push_back (trackName (track.name));
            addNotes (events, track);
            appendChunk (file, events, sequence.length);
        }

        return file;
    }
}
