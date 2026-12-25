#include <catch2/catch_test_macros.hpp>

#include "AllocationTracker.h"
#include "VoiceTestSupport.h"

#include <decatrack/core/midi/PatternExport.h>
#include <decatrack/core/model/ProjectSerializer.h>
#include <decatrack/core/render/SamplerProcessor.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

using namespace decatrack;
using namespace decatrack::test;
using model::ParamId;

// Notes MIDI reçues par les pistes en MIDI IN (SamplerProcessor::addMidiInput).
namespace
{
    constexpr int kTotal = 24000; // 48 kHz, 120 BPM : un pas = 6000 échantillons

    struct Note
    {
        int at, status, note, velocity;
    };

    model::Project makeProject (bool midiInput = true)
    {
        model::Project project;
        auto& part = project.editPart (0, project.pattern (0, 0).partIndex);
        part.track (0).machine = model::MachineType::Flex;
        part.track (0).sampleSlot = 0;
        project.setTrackMidiInput (0, midiInput);
        return project;
    }

    struct Output
    {
        std::vector<float> left;
        std::size_t midiEvents = 0;
        int notes = 0;

        float peak (int from, int to) const
        {
            float result = 0.0f;

            for (int i = from; i < to; ++i)
                result = std::max (result, std::abs (left[static_cast<std::size_t> (i)]));

            return result;
        }
    };

    Output play (const model::Project& project, VoiceSampleFixture& fixture, const std::vector<Note>& notes,
                   int blockSize = 512, bool playing = false, std::size_t* allocations = nullptr)
    {
        rt::SnapshotExchange<model::Project> projects;
        projects.publish (std::make_unique<model::Project> (project));
        render::SamplerProcessor sampler (projects, fixture.manager);
        Transport transport;
        transport.prepare (48000.0);
        transport.setInternalTempo (120.0);
        transport.setInternalPlaying (playing);
        sampler.prepare (48000.0, blockSize, 2);

        Output out;
        out.left.reserve (kTotal);
        std::vector<float> l (static_cast<std::size_t> (blockSize)), r (l);

        for (int done = 0; done < kTotal;)
        {
            const int n = std::min (blockSize, kTotal - done);
            fixture.service();
            std::fill (l.begin(), l.end(), 0.0f);
            std::fill (r.begin(), r.end(), 0.0f);
            float* channels[] = { l.data(), r.data() };

            {
                const ScopedAllocationCounter counter;

                for (const auto& e : notes)
                    if (e.at >= done && e.at < done + n)
                        sampler.addMidiInput (e.at - done, static_cast<std::uint8_t> (e.status),
                                              static_cast<std::uint8_t> (e.note), static_cast<std::uint8_t> (e.velocity));

                transport.beginBlock (nullptr, n);
                sampler.process (transport, { channels, 2, n });

                if (allocations != nullptr)
                    *allocations += counter.allocations();
            }

            out.midiEvents += sampler.midiOutput().size();
            out.left.insert (out.left.end(), l.begin(), l.begin() + n);
            done += n;
        }

        out.notes = sampler.notesStarted();
        return out;
    }
}

TEST_CASE ("MIDI input plays the track of its channel from the note on to the note off")
{
    VoiceSampleFixture fixture ("midiin-note", makeConstant (2, 48000, 0.5f), 48000);
    const auto out = play (makeProject(), fixture, { { 1000, 0x90, 60, 127 }, { 9000, 0x80, 60, 0 } });

    CHECK (out.notes == 1);
    CHECK (out.peak (0, 1000) == 0.0f);
    CHECK (out.peak (2000, 9000) > 0.1f);
    CHECK (out.peak (20000, kTotal) == 0.0f);
    CHECK (out.midiEvents == 0);
}

TEST_CASE ("MIDI input follows the track channel and ignores tracks without MIDI IN")
{
    VoiceSampleFixture fixture ("midiin-channel", makeConstant (2, 48000, 0.5f), 48000);

    CHECK (play (makeProject(), fixture, { { 0, 0x91, 60, 100 } }).notes == 0);
    CHECK (play (makeProject (false), fixture, { { 0, 0x90, 60, 100 } }).notes == 0);

    auto moved = makeProject();
    moved.setTrackMidiChannel (0, 5);
    CHECK (play (moved, fixture, { { 0, 0x94, 60, 100 } }).notes == 1);
}

TEST_CASE ("MIDI input velocity sets the volume and note 72 plays one octave up")
{
    VoiceSampleFixture ramp ("midiin-pitch", makeRamp (2, 48000), 48000);
    const auto base = play (makeProject(), ramp, { { 0, 0x90, 60, 127 } });
    const auto octave = play (makeProject(), ramp, { { 0, 0x90, 72, 127 } });
    const auto soft = play (makeProject(), ramp, { { 0, 0x90, 60, 64 } });

    CHECK (std::abs (octave.left[4000] - base.left[8000]) < 0.01f * std::abs (base.left[8000]));
    CHECK (std::abs (soft.left[8000] / base.left[8000] - 64.0f / 127.0f) < 0.001f);
}

TEST_CASE ("MIDI input note 36 plus n plays slice n plus 1 of a sliced track")
{
    VoiceSampleFixture ramp ("midiin-slice", makeRamp (2, 48000), 48000);
    auto project = makeProject();
    model::SampleSetup setup;
    setup.slices = 4;
    project.setSampleSetup (model::MachineType::Flex, 0, setup);
    project.editPart (0, 0).track (0).setParam (ParamId::Slice, 1.0f);

    const auto first = play (project, ramp, { { 0, 0x90, 36, 127 } });
    const auto third = play (project, ramp, { { 0, 0x90, 38, 127 } });

    CHECK (std::abs (third.left[2000]) > std::abs (first.left[2000]) * 5.0f);
    CHECK (play (project, ramp, { { 0, 0x90, 40, 127 } }).notes == 0); // pas de slice 5
}

TEST_CASE ("MIDI input replaces the sample trigs of the track but not the export")
{
    VoiceSampleFixture fixture ("midiin-trigs", makeConstant (2, 48000, 0.5f), 48000);
    auto project = makeProject();
    project.editPattern (0, 0).step (0, 1).trig = model::TrigType::Sample;

    const auto out = play (project, fixture, {}, 512, true);
    CHECK (out.notes == 0);
    CHECK (out.midiEvents == 0);
    CHECK (midifile::exportSequence (project, {}).tracks.size() == 1);

    project.setTrackMidiInput (0, false);
    CHECK (play (project, fixture, {}, 512, true).notes == 1);
}

TEST_CASE ("MIDI input of two consecutive notes does not cut the second one")
{
    VoiceSampleFixture fixture ("midiin-legato", makeConstant (2, 48000, 0.5f), 48000);
    const auto out = play (makeProject(), fixture, { { 0, 0x90, 60, 127 }, { 8000, 0x90, 60, 127 }, { 8000, 0x80, 60, 0 } });

    CHECK (out.peak (20000, kTotal) > 0.1f);
}

TEST_CASE ("MIDI input render does not depend on the block size and does not allocate")
{
    VoiceSampleFixture fixture ("midiin-blocks", makeRamp (2, 48000), 48000);
    const std::vector<Note> notes { { 37, 0x90, 67, 90 }, { 5001, 0x80, 67, 0 }, { 7003, 0x90, 55, 127 }, { 15000, 0xB0, 123, 0 } };
    std::size_t allocations = 0;
    const auto reference = play (makeProject(), fixture, notes, 512, true, &allocations);

    CHECK (allocations == 0);

    for (const int size : { 1, 64, 1000, 4096 })
        CHECK (play (makeProject(), fixture, notes, size, true).left == reference.left);
}

TEST_CASE ("MIDI input setting is saved with the project")
{
    const auto loaded = model::loadProject (model::saveProject (makeProject()));
    CHECK (loaded.ok());
    CHECK (loaded.project.trackMidiInput (0));
    CHECK_FALSE (loaded.project.trackMidiInput (1));
}
