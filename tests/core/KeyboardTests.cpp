#include <catch2/catch_test_macros.hpp>

#include "AllocationTracker.h"
#include "VoiceTestSupport.h"

#include <decatrack/core/midi/MidiSettings.h>
#include <decatrack/core/render/SamplerProcessor.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

using namespace decatrack;
using namespace decatrack::test;
using model::ParamId;
using render::KeyboardAction;
using render::KeyboardSetup;

// Clavier MIDI : les notes jouent comme les pads CHROM, SLICE et SLOT (SamplerProcessor::setKeyboard).
namespace
{
    constexpr int kTotal = 24000; // 48 kHz, 120 BPM

    struct Note
    {
        int at, status, note, velocity;
    };

    model::Project makeProject()
    {
        model::Project project;
        auto& part = project.editPart (0, project.pattern (0, 0).partIndex);

        for (int t = 0; t < 2; ++t)
        {
            part.track (t).machine = model::MachineType::Flex;
            part.track (t).sampleSlot = 0;
        }

        return project;
    }

    struct Output
    {
        std::vector<float> left;
        std::vector<render::KeyboardNote> played;
        int notes = 0;
        std::size_t allocations = 0;

        float peak (int from, int to) const
        {
            float result = 0.0f;

            for (int i = from; i < to; ++i)
                result = std::max (result, std::abs (left[static_cast<std::size_t> (i)]));

            return result;
        }
    };

    Output play (const model::Project& project, VoiceSampleFixture& fixture, const KeyboardSetup& setup,
                 const std::vector<Note>& notes)
    {
        rt::SnapshotExchange<model::Project> projects;
        projects.publish (std::make_unique<model::Project> (project));
        render::SamplerProcessor sampler (projects, fixture.manager);
        sampler.setKeyboard (setup);
        Transport transport;
        transport.prepare (48000.0);
        transport.setInternalTempo (120.0);
        sampler.prepare (48000.0, 512, 2);

        Output out;
        out.left.reserve (kTotal);
        std::vector<float> l (512), r (512);

        for (int done = 0; done < kTotal;)
        {
            const int n = std::min (512, kTotal - done);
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
                out.allocations += counter.allocations();
            }

            out.left.insert (out.left.end(), l.begin(), l.begin() + n);
            done += n;
        }

        for (render::KeyboardNote note; sampler.popKeyboardNote (note);)
            out.played.push_back (note);

        out.notes = sampler.notesStarted();
        return out;
    }
}

TEST_CASE ("keyboard on the common channel plays the selected track and reports the note")
{
    VoiceSampleFixture ramp ("keys-chrom", makeRamp (2, 48000), 48000);
    const KeyboardSetup setup { 3, 1, KeyboardAction::Chrom, 0 };
    const auto base = play (makeProject(), ramp, setup, { { 0, 0x92, 60, 127 } });
    const auto octave = play (makeProject(), ramp, setup, { { 0, 0x92, 72, 127 } });

    CHECK (base.notes == 1);
    CHECK (base.allocations == 0);
    REQUIRE (base.played.size() == 1);
    CHECK (base.played[0].track == 1);
    CHECK (base.played[0].value == 0);
    REQUIRE (octave.played.size() == 1);
    CHECK (octave.played[0].value == 12);
    CHECK (std::abs (octave.left[4000] - base.left[8000]) < 0.01f * std::abs (base.left[8000]));
    CHECK (play (makeProject(), ramp, setup, { { 0, 0x90, 60, 127 } }).notes == 0); // autre canal
    CHECK (play (makeProject(), ramp, {}, { { 0, 0x90, 60, 127 } }).notes == 0);    // coupé
}

TEST_CASE ("keyboard on track channels plays the track of the channel and releases it")
{
    VoiceSampleFixture fixture ("keys-tracks", makeConstant (2, 48000, 0.5f), 48000);
    const KeyboardSetup setup { KeyboardSetup::kTrackChannels, 0, KeyboardAction::Chrom, 0 };
    const auto out = play (makeProject(), fixture, setup, { { 1000, 0x91, 60, 127 }, { 9000, 0x81, 60, 0 } });

    REQUIRE (out.played.size() == 1);
    CHECK (out.played[0].track == 1);
    CHECK (out.peak (0, 1000) == 0.0f);
    CHECK (out.peak (2000, 9000) > 0.1f);
    CHECK (out.peak (20000, kTotal) == 0.0f);
}

TEST_CASE ("keyboard plays slices and slots like the pads")
{
    VoiceSampleFixture ramp ("keys-slice", makeRamp (2, 48000), 48000);
    auto project = makeProject();
    model::SampleSetup sample;
    sample.slices = 4;
    project.setSampleSetup (model::MachineType::Flex, 0, sample);

    const KeyboardSetup slice { 1, 0, KeyboardAction::Slice, 0 };
    const auto first = play (project, ramp, slice, { { 0, 0x90, 36, 127 } });
    const auto third = play (project, ramp, slice, { { 0, 0x90, 38, 127 } });
    REQUIRE (third.played.size() == 1);
    CHECK (third.played[0].value == 3);
    CHECK (third.left[4000] > first.left[4000]);
    CHECK (play (project, ramp, slice, { { 0, 0x90, 40, 127 } }).notes == 0); // pas de slice 5

    const KeyboardSetup slot { 1, 0, KeyboardAction::Slot, 0 };
    const auto played = play (project, ramp, slot, { { 0, 0x90, 36, 127 } });
    REQUIRE (played.played.size() == 1);
    CHECK (played.played[0].value == 0);
    CHECK (play (project, ramp, slot, { { 0, 0x90, 40, 127 } }).notes == 0); // slot vide
}

TEST_CASE ("keyboard auto channel plays the selected track next to the track channels")
{
    VoiceSampleFixture fixture ("keys-auto", makeConstant (2, 48000, 0.5f), 48000);
    const KeyboardSetup setup { KeyboardSetup::kTrackChannels, 1, KeyboardAction::Chrom, 0, 11 };
    const auto out = play (makeProject(), fixture, setup, { { 1000, 0x9A, 60, 127 }, { 9000, 0x8A, 60, 0 } });

    REQUIRE (out.played.size() == 1);
    CHECK (out.played[0].track == 1);
    CHECK (out.allocations == 0);
}

TEST_CASE ("keyboard notes follow the scale of the track")
{
    VoiceSampleFixture ramp ("keys-scale", makeRamp (2, 48000), 48000);
    const KeyboardSetup setup { 3, 1, KeyboardAction::Chrom, 0 };
    auto project = makeProject();
    auto& part = project.editPart (0, project.pattern (0, 0).partIndex);
    part.track (1).setParam (ParamId::ArpScale, 2.0f); // MIN
    part.track (1).setParam (ParamId::ArpRoot, 9.0f);  // La

    // Do dièse (61) hors de la mineur : descend sur do (60) ; la (69) reste.
    const auto out = play (project, ramp, setup, { { 0, 0x92, 61, 127 }, { 4000, 0x92, 69, 127 } });
    REQUIRE (out.played.size() == 2);
    CHECK (out.played[0].value == 0);
    CHECK (out.played[1].value == 9);
}

TEST_CASE ("folded CHROM pads play the notes of the scale in order")
{
    constexpr int kMajor = 1;
    CHECK (midi::foldedSemitones (3, 0, 5) == 3); // sans gamme : inchange
    CHECK (midi::foldedSemitones (0, kMajor, 0) == 0);
    CHECK (midi::foldedSemitones (1, kMajor, 0) == 2);
    CHECK (midi::foldedSemitones (6, kMajor, 0) == 11);
    CHECK (midi::foldedSemitones (7, kMajor, 0) == 12);
    CHECK (midi::foldedSemitones (8, kMajor, 2) == 16); // re majeur, une octave plus haut : mi
    CHECK (midi::snapSemitones (-1, kMajor, 0) == -1);
    CHECK (midi::snapSemitones (-2, kMajor, 0) == -3);
}
