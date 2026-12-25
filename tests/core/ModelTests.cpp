#include <catch2/catch_test_macros.hpp>

#include <decatrack/core/model/Project.h>

#include <limits>

using namespace decatrack;
using namespace decatrack::model;

TEST_CASE ("Project defaults use kNumTracks and per track MIDI channels", "[core][model]")
{
    const Project project;

    CHECK (project.tracks.size() == static_cast<std::size_t> (kNumTracks));
    CHECK (project.tempo == kDefaultTempo);
    CHECK (project.name.empty());

    for (int t = 0; t < kNumTracks; ++t)
        CHECK (project.trackMidiChannel (t) == defaultTrackMidiChannel (t));

    const auto& pattern = project.pattern (0, 0);
    CHECK (pattern.tracks.size() == static_cast<std::size_t> (kNumTracks));
    CHECK (pattern.length == kDefaultPatternLength);
    CHECK (pattern.partIndex == 0);
    CHECK (project.part (0, 0).tracks.size() == static_cast<std::size_t> (kNumTracks));
    CHECK (project.part (0, 0).track (0).param (ParamId::Volume) == paramInfo (ParamId::Volume).defaultValue);
}

TEST_CASE ("Project MIDI channel and tempo setters clamp their input", "[core][model]")
{
    Project project;

    project.setTrackMidiChannel (2, 16);
    CHECK (project.trackMidiChannel (2) == 16);

    project.setTrackMidiChannel (2, 0);
    CHECK (project.trackMidiChannel (2) == 1);

    project.setTrackMidiChannel (2, 99);
    CHECK (project.trackMidiChannel (2) == kNumMidiChannels);

    // Piste inexistante : ignoré sans planter.
    project.setTrackMidiChannel (kNumTracks, 5);
    project.setTrackMidiChannel (-1, 5);

    project.setTempo (1000.0);
    CHECK (project.tempo == kMaxTempo);
    project.setTempo (1.0);
    CHECK (project.tempo == kMinTempo);
}

TEST_CASE ("Default patterns and parts share one instance", "[core][model][cow]")
{
    const Project project;

    CHECK (project.banks[0].patterns[0].sharesWith (project.banks[15].patterns[15]));
    CHECK (project.banks[0].parts[0].sharesWith (project.banks[3].parts[3]));
    CHECK (project.banks[0].patterns[0].isDefault());
}

TEST_CASE ("Editing a copied project leaves the original untouched", "[core][model][cow]")
{
    Project original;
    original.editPattern (1, 2).step (3, 4).trig = TrigType::Sample;

    Project copy = original;
    CHECK (copy == original);
    CHECK (copy.banks[1].patterns[2].sharesWith (original.banks[1].patterns[2]));

    copy.editPattern (1, 2).step (3, 5).trig = TrigType::Lock;

    CHECK_FALSE (copy.banks[1].patterns[2].sharesWith (original.banks[1].patterns[2]));
    CHECK (original.pattern (1, 2).step (3, 5).trig == TrigType::None);
    CHECK (copy.pattern (1, 2).step (3, 4).trig == TrigType::Sample);
    CHECK_FALSE (copy == original);

    // Les patterns non modifiés restent partagés.
    CHECK (copy.banks[0].patterns[0].sharesWith (original.banks[0].patterns[0]));

    // Les valeurs par défaut partagées ne sont jamais modifiées.
    const Project fresh;
    CHECK (fresh.pattern (1, 2).step (3, 4).trig == TrigType::None);
}

TEST_CASE ("Editing an unshared pattern works in place", "[core][model][cow]")
{
    Project project;
    Pattern& first = project.editPattern (0, 0); // clone de l'instance par défaut
    Pattern& second = project.editPattern (0, 0); // déjà propre au projet : même objet

    CHECK (&first == &second);
}

TEST_CASE ("Step locks stay sorted unique and clamped", "[core][model][plock]")
{
    Step step;

    step.setLock (ParamId::Pan, 0.5f);
    step.setLock (ParamId::Pitch, 100.0f);
    step.setLock (ParamId::Volume, 0.25f);
    step.setLock (ParamId::Pan, -0.5f);

    REQUIRE (step.locks.size() == 3);
    CHECK (step.locks[0].param == ParamId::Pitch);
    CHECK (step.locks[1].param == ParamId::Volume);
    CHECK (step.locks[2].param == ParamId::Pan);

    CHECK (step.locks[0].value == paramInfo (ParamId::Pitch).maxValue);
    CHECK (step.findLock (ParamId::Pan)->value == -0.5f);
    CHECK (step.findLock (ParamId::Start) == nullptr);

    CHECK (step.removeLock (ParamId::Volume));
    CHECK_FALSE (step.removeLock (ParamId::Volume));
    CHECK (step.locks.size() == 2);
    CHECK_FALSE (step.isDefault());
}

TEST_CASE ("Pattern length and part index are clamped", "[core][model]")
{
    Pattern pattern;

    pattern.setLength (0);
    CHECK (pattern.length == 1);
    pattern.setLength (kMaxSteps + 10);
    CHECK (pattern.length == kMaxSteps);

    pattern.setPartIndex (kPartsPerBank);
    CHECK (pattern.partIndex == kPartsPerBank - 1);
    pattern.setPartIndex (-3);
    CHECK (pattern.partIndex == 0);
}

TEST_CASE ("Track sound params are clamped and NaN is rejected", "[core][model]")
{
    TrackSound sound;

    sound.setParam (ParamId::Volume, 2.0f);
    CHECK (sound.param (ParamId::Volume) == 1.0f);

    sound.setParam (ParamId::Pan, std::numeric_limits<float>::quiet_NaN());
    CHECK (sound.param (ParamId::Pan) == paramInfo (ParamId::Pan).minValue);
}

TEST_CASE ("partForPattern follows the pattern part index", "[core][model]")
{
    Project project;
    project.editPart (2, 3).track (0).sampleSlot = 7;
    project.editPattern (2, 5).setPartIndex (3);

    CHECK (project.partForPattern (2, 5).track (0).sampleSlot == 7);
    CHECK (project.partForPattern (2, 4).track (0).sampleSlot == -1);
}
