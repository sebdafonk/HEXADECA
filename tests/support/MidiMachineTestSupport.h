#pragma once

#include "AllocationTracker.h"
#include "VoiceTestSupport.h"

#include <decatrack/core/render/SamplerProcessor.h>

#include <algorithm>
#include <memory>
#include <vector>

// Machine MIDI : rendu du moteur complet et lecture de la sortie MIDI (tests/core/MidiMachineTests.cpp, MidiArpTests.cpp).
namespace decatrack::test::mm
{
    using model::ParamId;

    constexpr int kStep = 6000; // 48 kHz, 120 BPM
    constexpr int kTotal = 8 * kStep;

    struct Msg
    {
        std::int64_t at;
        int status, a, b;

        bool operator== (const Msg&) const = default;
    };

    inline model::Project makeProject()
    {
        model::Project project;
        auto& part = project.editPart (0, project.pattern (0, 0).partIndex);
        part.track (0).machine = model::MachineType::Midi;
        project.editPattern (0, 0).step (0, 0).trig = model::TrigType::Sample;
        return project;
    }

    inline model::TrackSound& sound (model::Project& project, int track = 0)
    {
        return project.editPart (0, project.pattern (0, 0).partIndex).track (track);
    }

    struct Result
    {
        std::vector<Msg> messages;
        std::vector<float> left;
        std::size_t allocations = 0;
    };

    inline Result play (const model::Project& project, std::vector<int> blocks = { 512 }, int total = kTotal)
    {
        VoiceSampleFixture fixture ("midi-machine", makeConstant (2, 48000, 0.5f), 48000);
        rt::SnapshotExchange<model::Project> projects;
        projects.publish (std::make_unique<model::Project> (project));
        render::SamplerProcessor sampler (projects, fixture.manager);
        Transport transport;
        transport.prepare (48000.0);
        transport.setInternalTempo (120.0);
        transport.setInternalPlaying (true);
        const int max = *std::max_element (blocks.begin(), blocks.end());
        sampler.prepare (48000.0, max, 2);

        Result result;
        std::vector<float> l (static_cast<std::size_t> (max)), r (l);
        std::size_t index = 0;

        for (std::int64_t done = 0; done < total; ++index)
        {
            const int n = std::min (blocks[index % blocks.size()], static_cast<int> (total - done));
            fixture.service();
            std::fill (l.begin(), l.end(), 0.0f);
            std::fill (r.begin(), r.end(), 0.0f);
            float* channels[] = { l.data(), r.data() };

            {
                const ScopedAllocationCounter counter;
                transport.beginBlock (nullptr, n);
                sampler.process (transport, { channels, 2, n });
                result.allocations += counter.allocations();
            }

            for (const auto& e : sampler.midiOutput())
                result.messages.push_back ({ done + e.offset, e.status, e.note, e.velocity });

            result.left.insert (result.left.end(), l.begin(), l.begin() + n);
            done += n;
        }

        std::stable_sort (result.messages.begin(), result.messages.end(), [] (const Msg& x, const Msg& y) { return x.at < y.at; });
        return result;
    }

    inline std::vector<Msg> notes (const Result& r, bool on)
    {
        std::vector<Msg> list;

        for (const auto& m : r.messages)
            if ((m.status & 0xF0) == (on ? 0x90 : 0x80))
                list.push_back (m);

        return list;
    }

    inline std::vector<Msg> ofType (const Result& r, int type)
    {
        std::vector<Msg> list;

        for (const auto& m : r.messages)
            if ((m.status & 0xF0) == type)
                list.push_back (m);

        return list;
    }
}
