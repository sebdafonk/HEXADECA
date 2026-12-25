#include <catch2/catch_test_macros.hpp>

#include "SequencerTestSupport.h"

#include <decatrack/core/midi/PatternExport.h>

using namespace decatrack;
using namespace decatrack::test;

namespace
{
    struct Parsed
    {
        std::uint32_t at = 0;
        int status = 0;
        int data1 = 0, data2 = 0;
    };

    // Lecture minimale d'un fichier écrit par writeMidiFile (événements de tous les blocs).
    std::vector<std::vector<Parsed>> parse (const std::vector<std::uint8_t>& file, int& format, int& division)
    {
        std::size_t p = 0;
        const auto read = [&] (int bytes)
        {
            std::uint32_t value = 0;

            for (int i = 0; i < bytes; ++i)
                value = (value << 8) | file.at (p++);

            return value;
        };
        const auto variable = [&]
        {
            std::uint32_t value = 0;
            std::uint8_t byte = 0;

            do
            {
                byte = file.at (p++);
                value = (value << 7) | (byte & 0x7Fu);
            }
            while ((byte & 0x80u) != 0);

            return value;
        };

        REQUIRE (read (4) == 0x4D546864u); // MThd
        REQUIRE (read (4) == 6u);
        format = static_cast<int> (read (2));
        const int chunks = static_cast<int> (read (2));
        division = static_cast<int> (read (2));
        std::vector<std::vector<Parsed>> result;

        for (int c = 0; c < chunks; ++c)
        {
            REQUIRE (read (4) == 0x4D54726Bu); // MTrk
            const auto size = read (4);
            const auto end = p + size;
            std::vector<Parsed> events;
            std::uint32_t time = 0;

            while (p < end)
            {
                time += variable();
                Parsed event { time, static_cast<int> (read (1)), 0, 0 };

                if (event.status == 0xFF)
                {
                    event.data1 = static_cast<int> (read (1));
                    const auto length = variable();

                    for (std::uint32_t i = 0; i < length; ++i)
                        event.data2 = (event.data2 << 8) | file.at (p++);
                }
                else
                {
                    event.data1 = static_cast<int> (read (1));
                    event.data2 = static_cast<int> (read (1));
                }

                events.push_back (event);
            }

            REQUIRE (p == end);
            result.push_back (events);
        }

        REQUIRE (p == file.size());
        return result;
    }
}

TEST_CASE ("MIDI file is a valid standard file", "[core][midi]")
{
    model::Project project;
    addAllSteps (project.editPattern (0, 0), 0);
    addTrigs (project.editPattern (0, 0), 1, { 0 });

    const auto sequence = midifile::exportSequence (project, {});

    for (const bool single : { false, true })
    {
        int format = -1, division = 0;
        const auto chunks = parse (midifile::writeMidiFile (sequence, single), format, division);

        CHECK (format == (single ? 0 : 1));
        CHECK (division == midifile::kTicksPerQuarter);
        REQUIRE (chunks.size() == (single ? 1u : 3u));

        int on = 0, off = 0, held = 0;

        for (const auto& chunk : chunks)
        {
            // Fin de piste à la longueur du pattern.
            REQUIRE_FALSE (chunk.empty());
            CHECK (chunk.back().status == 0xFF);
            CHECK (chunk.back().data1 == 0x2F);
            CHECK (chunk.back().at == sequence.length);

            for (const auto& event : chunk)
            {
                if ((event.status & 0xF0) == 0x90)
                {
                    ++on;
                    ++held;
                    CHECK (held <= 2); // note off avant la note on suivante
                }
                else if ((event.status & 0xF0) == 0x80)
                {
                    ++off;
                    --held;
                }
                else if (event.data1 == 0x51)
                {
                    CHECK (event.data2 == 500000); // 120 BPM
                }
            }
        }

        CHECK (on == 17);
        CHECK (off == 17);
    }
}
