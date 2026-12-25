#include <catch2/catch_test_macros.hpp>

#include "AllocationTracker.h"
#include "VoiceTestSupport.h"

#include <decatrack/core/render/SamplerProcessor.h>
#include <decatrack/core/session/NoteRecording.h>

#include <functional>
#include <memory>
#include <optional>
#include <vector>

using namespace decatrack;
using namespace decatrack::test;
using model::ParamId;
using Kind = render::RecordedNote::Kind;

// Enregistrement des notes reçues sur les pas (SamplerProcessor::setRecordTrack).
namespace
{
    constexpr int kStep = 6000; // 48 kHz, 120 BPM
    constexpr int kBlock = 64;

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

    struct Take
    {
        model::Project project;
        std::vector<render::RecordedNote> recorded;
        int notes = 0;
    };

    // Comme le plugin : entre deux blocs, l'interface écrit les notes rendues et republie.
    Take record (model::Project project, VoiceSampleFixture& fixture, const std::vector<Note>& notes, int total,
                 int armed = 0, bool playing = true, int keyboardChannel = 0,
                 std::optional<render::KeyboardAction> pads = std::nullopt,
                 const std::function<void (render::SamplerProcessor&, int)>& keys = {})
    {
        rt::SnapshotExchange<model::Project> projects;
        projects.publish (std::make_unique<model::Project> (project));
        render::SamplerProcessor sampler (projects, fixture.manager);
        Transport transport;
        transport.prepare (48000.0);
        transport.setInternalTempo (120.0);
        transport.setInternalPlaying (playing);
        sampler.prepare (48000.0, kBlock, 2);
        sampler.setRecordTrack (armed, pads);
        sampler.setKeyboard ({ keyboardChannel, 0 });

        Take take;
        std::vector<float> l (kBlock), r (kBlock);
        std::size_t allocations = 0;

        for (int done = 0; done < total; done += kBlock)
        {
            fixture.service();
            float* channels[] = { l.data(), r.data() };

            {
                const ScopedAllocationCounter counter;

                for (const auto& e : notes)
                    if (e.at >= done && e.at < done + kBlock)
                        sampler.addMidiInput (e.at - done, static_cast<std::uint8_t> (e.status),
                                              static_cast<std::uint8_t> (e.note), static_cast<std::uint8_t> (e.velocity));

                if (keys)
                    keys (sampler, done);

                transport.beginBlock (nullptr, kBlock);
                sampler.process (transport, { channels, 2, kBlock });
                allocations += counter.allocations();
            }

            bool changed = false;

            for (render::RecordedNote note; sampler.popRecordedNote (note);)
            {
                take.recorded.push_back (note);
                changed = session::applyRecordedNote (project, note) || changed;
            }

            if (changed)
                projects.publish (std::make_unique<model::Project> (project));
        }

        CHECK (allocations == 0);
        take.notes = sampler.notesStarted();
        take.project = project;
        return take;
    }

    const model::Step& stepOf (const Take& take, int step) { return take.project.pattern (0, 0).step (0, step); }

    float lockOf (const model::Step& step, ParamId id)
    {
        const auto* lock = step.findLock (id);
        REQUIRE (lock != nullptr);
        return lock->value;
    }
}

TEST_CASE ("Recording writes each note on the nearest step with pitch, velocity and length")
{
    VoiceSampleFixture fixture ("rec-nearest", makeConstant (2, 48000, 0.5f), 48000);
    const auto take = record (makeProject(), fixture,
                              { { 100, 0x90, 60, 127 }, { 3100, 0x80, 60, 0 },
                                { 2 * kStep - 900, 0x90, 63, 64 }, { 2 * kStep + 11100, 0x80, 63, 0 },
                                { 6 * kStep + 1200, 0x90, 55, 100 }, { 6 * kStep + 1300, 0x80, 55, 0 } },
                              8 * kStep);

    CHECK (stepOf (take, 0).trig == model::TrigType::Sample);
    CHECK (lockOf (stepOf (take, 0), ParamId::Pitch) == 0.0f);
    CHECK (lockOf (stepOf (take, 0), ParamId::Volume) == 1.0f);
    CHECK (lockOf (stepOf (take, 0), ParamId::Gate) == 0.5f);
    CHECK (lockOf (stepOf (take, 2), ParamId::Pitch) == 3.0f);
    CHECK (lockOf (stepOf (take, 2), ParamId::Gate) == 2.0f);
    CHECK (lockOf (stepOf (take, 6), ParamId::Pitch) == -5.0f);
    CHECK (lockOf (stepOf (take, 6), ParamId::Gate) == 0.125f);
    CHECK_FALSE (stepOf (take, 1).hasTrig());
    CHECK_FALSE (take.project.trackMidiInput (0)); // les pas enregistrés doivent jouer
}

TEST_CASE ("A note recorded ahead of its step is not played a second time")
{
    VoiceSampleFixture fixture ("rec-early", makeConstant (2, 48000, 0.5f), 48000);
    const auto take = record (makeProject (false), fixture,
                              { { kStep - 1000, 0x90, 60, 127 }, { kStep - 500, 0x80, 60, 0 } }, 3 * kStep);

    CHECK (stepOf (take, 1).trig == model::TrigType::Sample);
    CHECK (take.notes == 1);
}

TEST_CASE ("Recording overdubs a MIDI IN track: its steps play and the other ones stay")
{
    VoiceSampleFixture fixture ("rec-overdub", makeConstant (2, 48000, 0.5f), 48000);
    auto project = makeProject();
    auto& first = project.editPattern (0, 0).step (0, 1);
    first.trig = model::TrigType::Sample;
    first.setLock (ParamId::Pitch, 7.0f);

    CHECK (record (project, fixture, {}, 3 * kStep, -1).notes == 0); // MIDI IN : les trigs se taisent
    CHECK (record (project, fixture, {}, 3 * kStep).notes == 1);     // armée : ils jouent

    const auto take = record (project, fixture, { { 2 * kStep, 0x90, 62, 90 }, { 2 * kStep + 3000, 0x80, 62, 0 } },
                              3 * kStep);
    CHECK (lockOf (stepOf (take, 1), ParamId::Pitch) == 7.0f);
    CHECK (lockOf (stepOf (take, 2), ParamId::Pitch) == 2.0f);
    CHECK (take.notes == 2);
}

TEST_CASE ("Recording takes only the armed track while the transport plays")
{
    VoiceSampleFixture fixture ("rec-filter", makeConstant (2, 48000, 0.5f), 48000);
    const std::vector<Note> notes { { 100, 0x90, 60, 127 }, { 2000, 0x80, 60, 0 } };

    CHECK (record (makeProject(), fixture, notes, kStep, -1).recorded.empty());
    CHECK (record (makeProject(), fixture, notes, kStep, 1).recorded.empty()); // autre canal
    CHECK (record (makeProject(), fixture, notes, kStep, 0, false).recorded.empty());

    // Sans MIDI IN ni clavier, la piste armée écoute quand même son canal.
    const auto take = record (makeProject (false), fixture, notes, kStep);
    CHECK (take.recorded.size() == 2);
    CHECK (take.notes == 1);
}

TEST_CASE ("Recording wraps a note played just before the end of the pattern to its first step")
{
    VoiceSampleFixture fixture ("rec-wrap", makeConstant (2, 48000, 0.5f), 48000);
    const auto take = record (makeProject(), fixture, { { 16 * kStep - 200, 0x90, 60, 127 } }, 16 * kStep);

    REQUIRE (take.recorded.size() == 1);
    CHECK (take.recorded.front().step == 0);
}

TEST_CASE ("Recording from the MIDI keyboard follows the pads and keeps the part gate")
{
    VoiceSampleFixture fixture ("rec-pads", makeConstant (2, 48000, 0.5f), 48000);
    auto project = makeProject (false);
    project.editPart (0, project.pattern (0, 0).partIndex).track (0).setParam (ParamId::Pitch, 2.0f);
    const auto take = record (project, fixture, { { 0, 0x90, 64, 127 }, { 1000, 0x80, 64, 0 } }, kStep, 0, true, 5);
    CHECK (lockOf (stepOf (take, 0), ParamId::Pitch) == 4.0f); // canal de la piste, pas celui du clavier : comme en MIDI IN

    const auto pads = record (project, fixture, { { 0, 0x94, 64, 127 }, { 1000, 0x84, 64, 0 } }, kStep, 0, true, 5);
    CHECK (lockOf (stepOf (pads, 0), ParamId::Pitch) == 6.0f); // Pitch de la part + 4
    CHECK (stepOf (pads, 0).findLock (ParamId::Gate) == nullptr);
}

TEST_CASE ("Recording writes the CHROM, SLICE and SLOT keys on the played steps")
{
    using Action = render::KeyboardAction;
    VoiceSampleFixture fixture ("rec-keys", makeConstant (2, 48000, 0.5f), 48000);
    const auto take = record (makeProject (false), fixture, {}, 5 * kStep, 0, true, 0, std::nullopt,
                              [] (render::SamplerProcessor& sampler, int done)
    {
        const auto at = [done] (int sample) { return done <= sample && sample < done + kBlock; };

        if (at (0))
            sampler.playNote (0, 5, 0, 0, Action::Chrom);
        if (at (kStep / 2 - 100))
            sampler.releaseNote (0);
        if (at (2 * kStep))
            sampler.playNote (0, 0, 3, 0, Action::Slice);
        if (at (2 * kStep + 100))
            sampler.releaseNote (0);
        if (at (4 * kStep))
            sampler.playNote (0, 0, 0, 2, Action::Slot);
    });

    CHECK (lockOf (stepOf (take, 0), ParamId::Pitch) == 5.0f);
    CHECK (stepOf (take, 0).findLock (ParamId::Volume) == nullptr);
    CHECK (stepOf (take, 0).findLock (ParamId::Gate) == nullptr); // plus courte que le Gate de la part
    CHECK (lockOf (stepOf (take, 2), ParamId::Slice) == 3.0f);
    CHECK (stepOf (take, 4).findLock (ParamId::SampleLock) != nullptr);
}

TEST_CASE ("While recording, incoming notes follow the pads on screen")
{
    VoiceSampleFixture fixture ("rec-mode", makeConstant (2, 48000, 0.5f), 48000);
    const auto take = record (makeProject(), fixture, { { 0, 0x90, 37, 127 }, { 1000, 0x80, 37, 0 } }, kStep, 0, true,
                              0, render::KeyboardAction::Slot);

    CHECK (stepOf (take, 0).findLock (ParamId::SampleLock) != nullptr);
    CHECK (stepOf (take, 0).findLock (ParamId::Pitch) == nullptr);
}

TEST_CASE ("Recorded notes carry their offset from the step in micro steps")
{
    VoiceSampleFixture fixture ("rec-micro", makeConstant (2, 48000, 0.5f), 48000);
    const auto take = record (makeProject(), fixture,
                              { { 2 * kStep + 1500, 0x90, 60, 127 }, { 5 * kStep - 1000, 0x90, 62, 127 } }, 6 * kStep);

    CHECK (stepOf (take, 2).microTiming == 6);
    CHECK (stepOf (take, 5).microTiming == -4);
    CHECK (take.notes == 2); // ni l'une ni l'autre ne rejoue depuis son pas
}
