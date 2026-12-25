#include <catch2/catch_test_macros.hpp>

#include "SequencerTestSupport.h"

#include <decatrack/core/midi/PatternExport.h>
#include <decatrack/core/seq/TrigParams.h>

#include <algorithm>
#include <cmath>
#include <string>

using namespace decatrack;
using namespace decatrack::test;
using midifile::ExportOptions;
using midifile::Note;
using model::ConditionType;
using model::ParamId;

namespace
{
    constexpr std::int64_t kTicksPerStep = midifile::kTicksPerQuarter / 4; // 240

    model::Pattern& first (model::Project& project) { return project.editPattern (0, 0); }

    std::vector<std::int64_t> starts (const midifile::Sequence& sequence, std::size_t track = 0)
    {
        std::vector<std::int64_t> result;

        if (track < sequence.tracks.size())
            for (const auto& note : sequence.tracks[track].notes)
                result.push_back (note.start);

        return result;
    }
}

TEST_CASE ("MIDI export writes one note per sample trig", "[core][midi]")
{
    model::Project project;
    addTrigs (first (project), 0, { 0, 4 });
    addTrigs (first (project), 2, { 8 });
    first (project).step (0, 4).setLock (ParamId::Pitch, 7.0f);
    first (project).step (0, 4).setLock (ParamId::Gate, 2.0f);
    first (project).step (0, 4).setLock (ParamId::Volume, 0.5f);

    const auto sequence = midifile::exportSequence (project, {});

    CHECK (sequence.length == 16 * kTicksPerStep);
    REQUIRE (sequence.tracks.size() == 2);
    CHECK (sequence.tracks[0].name == "T1");
    CHECK (sequence.tracks[0].channel == 1);
    CHECK (sequence.tracks[1].name == "T3");
    CHECK (sequence.tracks[1].channel == 3);

    const auto& notes = sequence.tracks[0].notes;
    REQUIRE (notes.size() == 2);
    CHECK (notes[0].start == 0);
    CHECK (notes[0].length == kTicksPerStep);
    CHECK (notes[0].note == seq::kMidiBaseNote);
    CHECK (notes[1].start == 4 * kTicksPerStep);
    CHECK (notes[1].length == 2 * kTicksPerStep);
    CHECK (notes[1].note == seq::kMidiBaseNote + 7);
    CHECK (notes[1].velocity == 64);
    REQUIRE (sequence.tempos.size() == 1);
    CHECK (sequence.tempos[0].bpm == project.tempo);
}

TEST_CASE ("MIDI export matches the notes the sequencer sends", "[core][midi]")
{
    model::Project project;
    auto& pattern = first (project);
    pattern.setSwing (62);
    pattern.setTrackLength (1, 12);
    addAllSteps (pattern, 0);
    addTrigs (pattern, 1, { 0, 3, 5, 11 });
    pattern.step (0, 2).setMicroTiming (-7);
    pattern.step (0, 5).setMicroTiming (11);
    pattern.step (0, 6).condition = model::makeCondition (static_cast<int> (ConditionType::Ratio), 2, 3);
    pattern.step (0, 7).condition = model::makeCondition (static_cast<int> (ConditionType::Probability), 50);
    pattern.step (0, 9).setLock (ParamId::Gate, 6.0f);

    ExportOptions options;
    options.cycles = 4;
    const auto sequence = midifile::exportSequence (project, options);

    // À 48 kHz et 120 BPM, un tick (1/960 de noire) vaut 25 échantillons.
    constexpr std::int64_t kSamplesPerTick = kQuarter / midifile::kTicksPerQuarter;
    SeqRun run;
    run.totalSamples = sequence.length * kSamplesPerTick;
    run.hostStartPpq = 0.0;
    const auto live = runSequencer (project, run);

    REQUIRE (sequence.tracks.size() == 2);

    for (int track = 0; track < 2; ++track)
    {
        const auto& notes = sequence.tracks[static_cast<std::size_t> (track)].notes;
        const auto trigs = live.trigs (track);
        REQUIRE (notes.size() == trigs.size());

        for (std::size_t i = 0; i < notes.size(); ++i)
        {
            CHECK (std::llabs (notes[i].start * kSamplesPerTick - trigs[i].sample) <= kSamplesPerTick);
            CHECK (notes[i].velocity == trigs[i].velocity);
            CHECK (notes[i].note == trigs[i].note);
            CHECK (notes[i].start + notes[i].length <= sequence.length);
        }
    }
}

TEST_CASE ("MIDI export unrolls conditions over several cycles", "[core][midi]")
{
    model::Project project;
    auto& pattern = first (project);
    addTrigs (pattern, 0, { 0, 4, 8, 12 });
    pattern.step (0, 4).condition = model::makeCondition (static_cast<int> (ConditionType::Ratio), 2, 2);
    pattern.step (0, 8).condition = model::makeCondition (static_cast<int> (ConditionType::Fill));
    pattern.step (0, 12).condition = model::makeCondition (static_cast<int> (ConditionType::First));

    CHECK (midifile::autoCycles (project, { 0 }) == 2);

    const auto sequence = midifile::exportSequence (project, {});
    CHECK (sequence.length == 2 * 16 * kTicksPerStep);
    CHECK (starts (sequence) == std::vector<std::int64_t> { 0, 12 * kTicksPerStep, 16 * kTicksPerStep, 20 * kTicksPerStep });

    ExportOptions options;
    options.cycles = 1;
    options.fill = true;
    CHECK (starts (midifile::exportSequence (project, options))
           == std::vector<std::int64_t> { 0, 8 * kTicksPerStep, 12 * kTicksPerStep });
}

TEST_CASE ("MIDI export counts the cycles of polymetry and probability", "[core][midi]")
{
    model::Project project;
    auto& pattern = first (project);
    addTrigs (pattern, 0, { 0 });
    CHECK (midifile::autoCycles (project, { 0 }) == 1);

    pattern.setTrackLength (1, 12); // 12 contre 16 : 3 passages
    addTrigs (pattern, 1, { 0 });
    CHECK (midifile::autoCycles (project, { 0 }) == 3);
    CHECK (midifile::autoCycles (project, { 0 }, 0) == 1); // la piste 1 seule

    pattern.step (0, 0).condition = model::makeCondition (static_cast<int> (ConditionType::Probability), 30);
    CHECK (midifile::autoCycles (project, { 0 }, 0) == 4);

    pattern.setTrackLength (1, 23); // 23 passages : au-delà du maximum
    CHECK (midifile::autoCycles (project, { 0 }) == midifile::kMaxExportCycles);
}

TEST_CASE ("MIDI export drops the early trig of the pass after the loop", "[core][midi]")
{
    model::Project project;
    addTrigs (first (project), 0, { 0, 8 });
    first (project).step (0, 0).setMicroTiming (-6);

    ExportOptions options;
    options.cycles = 2;
    const auto sequence = midifile::exportSequence (project, options);

    // Au départ, le premier pas joue sur la grille ; au passage suivant, en avance. Le trig en
    // avance du 3e passage, hors de la boucle, n'est pas écrit.
    CHECK (starts (sequence) == std::vector<std::int64_t> { 0, 8 * kTicksPerStep, 16 * kTicksPerStep - 60, 24 * kTicksPerStep });
    CHECK (sequence.tracks[0].notes.back().length == kTicksPerStep);
}

TEST_CASE ("MIDI export skips lock and record trigs", "[core][midi]")
{
    model::Project project;
    auto& pattern = first (project);
    addTrigs (pattern, 0, { 0 });
    pattern.step (0, 4).trig = model::TrigType::Lock;
    pattern.step (0, 4).setLock (ParamId::Volume, 0.2f);
    pattern.step (1, 0).record = true;

    const auto sequence = midifile::exportSequence (project, {});
    REQUIRE (sequence.tracks.size() == 1);
    CHECK (sequence.numNotes() == 1);

    CHECK (midifile::exportSequence (model::Project {}, {}).numNotes() == 0);
}

TEST_CASE ("MIDI export maps each slice to its own note", "[core][midi]")
{
    model::Project project;
    model::SampleSetup setup;
    setup.slices = 8;
    project.editPart (0, 0).track (0).sampleSlot = 0;
    project.setSampleSetup (model::MachineType::Flex, 0, setup);
    addTrigs (first (project), 0, { 0, 4, 8 });
    first (project).step (0, 4).setLock (ParamId::Slice, 1.0f);
    first (project).step (0, 8).setLock (ParamId::Slice, 8.0f);
    first (project).step (0, 8).setLock (ParamId::Pitch, 5.0f);

    const auto sequence = midifile::exportSequence (project, {});
    const auto& notes = sequence.tracks.at (0).notes;
    REQUIRE (notes.size() == 3);
    CHECK (notes[0].note == seq::kMidiBaseNote); // sans slice : la note suit Pitch
    CHECK (notes[1].note == midifile::kSliceBaseNote);
    CHECK (notes[2].note == midifile::kSliceBaseNote + 7);
}

TEST_CASE ("MIDI export follows the scene on the crossfader", "[core][midi]")
{
    model::Project project;
    addTrigs (first (project), 0, { 0 });
    auto& part = project.editPart (0, 0);
    part.scene (part.sideScene[model::kSceneSideB]).set (0, ParamId::Pitch, 12.0f);

    ExportOptions options;
    CHECK (midifile::exportSequence (project, options).tracks.at (0).notes.at (0).note == seq::kMidiBaseNote);

    options.crossfader = 1.0f;
    CHECK (midifile::exportSequence (project, options).tracks.at (0).notes.at (0).note == seq::kMidiBaseNote + 12);
}

TEST_CASE ("MIDI export renders a chain with its tempos", "[core][midi]")
{
    model::Project project;
    project.patternTempo = true;
    addTrigs (first (project), 0, { 0 });
    auto& second = project.editPattern (0, 1);
    second.setLength (8);
    second.setTempo (90.0);
    addTrigs (second, 0, { 2 });

    ExportOptions options;
    options.patterns = { 0, 1 };
    options.cycles = 2;
    const auto sequence = midifile::exportSequence (project, options);

    CHECK (sequence.length == 2 * 24 * kTicksPerStep);
    CHECK (starts (sequence) == std::vector<std::int64_t> { 0, 18 * kTicksPerStep, 24 * kTicksPerStep, 42 * kTicksPerStep });
    REQUIRE (sequence.tempos.size() == 4);
    CHECK (sequence.tempos[1].tick == 16 * kTicksPerStep);
    CHECK (sequence.tempos[1].bpm == 90.0);
    CHECK (midifile::exportName ("Live", options) == "Live - chaine");
}

TEST_CASE ("MIDI export can keep a single track", "[core][midi]")
{
    model::Project project;
    addTrigs (first (project), 0, { 0 });
    addTrigs (first (project), 4, { 1 });

    ExportOptions options;
    options.track = 4;
    const auto sequence = midifile::exportSequence (project, options);
    REQUIRE (sequence.tracks.size() == 1);
    CHECK (sequence.tracks[0].name == "T5");
    CHECK (midifile::exportName ("", options) == "HEXADECA - A01 T5");
}
