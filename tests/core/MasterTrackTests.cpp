#include "SamplerTestSupport.h"

#include <decatrack/core/mix/MixTargets.h>
#include <decatrack/core/model/ProjectSerializer.h>

#include <catch2/catch_approx.hpp>

#include <algorithm>
#include <array>
#include <cmath>

using namespace decatrack;
using decatrack::test::renderSamplerProject;
using Catch::Approx;

namespace
{
    // T1 : un trig sur un bruit en dents de scie.
    model::Project oneTrig (bool master)
    {
        model::Project project;
        project.masterTrack = master;
        project.editPart (0, 0).track (0).sampleSlot = 0;
        project.editPart (0, 0).track (0).setParam (model::ParamId::Gate, 16.0f);
        project.editPattern (0, 0).step (0, 0).trig = model::TrigType::Sample;
        return project;
    }

    render::MultiChannelBuffer render1s (const model::Project& project, std::vector<int> blocks = { 512 })
    {
        test::VoiceSampleFixture fixture ("master-track", test::makeRamp (2, 20000), 48000);
        return renderSamplerProject (project, fixture, std::move (blocks), 0.5);
    }

    bool sameChannel (const render::MultiChannelBuffer& a, const render::MultiChannelBuffer& b, int channel)
    {
        return std::equal (a.channel (channel), a.channel (channel) + a.numFrames(), b.channel (channel));
    }

    float peak (const render::MultiChannelBuffer& buffer, int channel)
    {
        float result = 0.0f;

        for (std::int64_t i = 0; i < buffer.numFrames(); ++i)
            result = std::max (result, std::fabs (buffer.channel (channel)[i]));

        return result;
    }

    constexpr int kMainLeft = 0;
    constexpr int kTrack1Left = trackOutputBus (0) * kChannelsPerBus;
}

TEST_CASE ("La piste master sans reglage laisse le mix intact", "[master]")
{
    const auto plain = render1s (oneTrig (false));
    const auto master = render1s (oneTrig (true));

    REQUIRE (peak (plain, kMainLeft) > 0.1f);

    for (int channel = 0; channel < kNumTrackBusChannels; ++channel) // le rendu n'a pas le bus Cue
    {
        if (channel / kChannelsPerBus == trackOutputBus (model::kMasterTrack))
            continue; // la piste master porte maintenant le mix

        CHECK (sameChannel (plain, master, channel));
    }
}

TEST_CASE ("La piste master traite le mix, pas les sorties separees", "[master]")
{
    const auto plain = render1s (oneTrig (false));

    auto project = oneTrig (true);
    auto mix = project.trackMix (model::kMasterTrack);
    mix.setLevelDb (-6.0f);
    project.setTrackMix (model::kMasterTrack, mix);

    const auto quieter = render1s (project);
    CHECK (peak (quieter, kMainLeft) == Approx (peak (plain, kMainLeft) * mix::decibelsToGain (-6.0f)).epsilon (0.001));
    CHECK (sameChannel (plain, quieter, kTrack1Left));

    // Un filtre passe-bas sur la piste master change le mix.
    auto& sound = project.editPart (0, 0).track (model::kMasterTrack);
    sound.setParam (model::ParamId::FilterType, 1.0f);
    sound.setParam (model::ParamId::FilterFreq, 200.0f);
    const auto filtered = render1s (project);
    CHECK_FALSE (sameChannel (filtered, quieter, kMainLeft));
    CHECK (sameChannel (plain, filtered, kTrack1Left));

    // Rendu indépendant de la taille des blocs.
    const auto irregular = render1s (project, { 1, 37, 4096 });
    CHECK (sameChannel (filtered, irregular, kMainLeft));
}

TEST_CASE ("La piste master et le mute ou solo, et le fichier", "[master]")
{
    auto project = oneTrig (true);

    auto solo = project.trackMix (0);
    solo.solo = true;
    project.setTrackMix (0, solo);
    CHECK (peak (render1s (project), kMainLeft) > 0.1f); // un solo ne coupe pas le master

    auto muted = project.trackMix (model::kMasterTrack);
    muted.mute = true;
    project.setTrackMix (model::kMasterTrack, muted);
    CHECK (peak (render1s (project), kMainLeft) == 0.0f);

    const auto reloaded = model::loadProject (model::saveProject (project));
    REQUIRE (reloaded.ok());
    CHECK (reloaded.project == project);
    CHECK (reloaded.project.masterTrack);
}

TEST_CASE ("Master track of a ten track file moves to the last track", "[core][mix][master][files]")
{
    constexpr int kOld = 9, kNew = model::kMasterTrack;
    model::Project old;
    old.masterTrack = true;
    old.setTrackMix (kOld, { .levelDb = -6.0f, .mute = true });
    old.editPattern (1, 2).step (kOld, 3).trig = model::TrigType::Lock;
    old.editPattern (1, 2).step (kOld, 3).setLock (model::ParamId::Volume, 0.25f);
    old.editPattern (1, 2).setTrackLength (kOld, 12);
    old.editPart (2, 1).track (kOld).setParam (model::ParamId::Volume, 0.5f);
    old.editPart (2, 1).scene (4).set (kOld, model::ParamId::Pan, -1.0f);

    // Un ancien fichier : le chunk MTRK n'a qu'un octet (pas le numéro de la piste).
    auto bytes = model::saveProject (old);
    const std::array<std::uint8_t, 4> tag { 'M', 'T', 'R', 'K' };
    const auto found = std::search (bytes.begin(), bytes.end(), tag.begin(), tag.end());
    REQUIRE (found != bytes.end());
    const auto at = static_cast<std::size_t> (found - bytes.begin());
    REQUIRE (bytes[at + 4] == 2); // longueur du chunk
    bytes[at + 4] = 1;
    bytes.erase (bytes.begin() + static_cast<std::ptrdiff_t> (at + 9));

    const auto loaded = model::loadProject (bytes);
    REQUIRE (loaded.ok());
    const auto& project = loaded.project;
    CHECK (project.masterTrack);
    CHECK (project.trackMix (kNew) == old.trackMix (kOld));
    CHECK (project.trackMix (kOld) == model::TrackMix {});
    CHECK (project.trackMidiChannel (kNew) == defaultTrackMidiChannel (kNew));
    CHECK (project.trackMidiChannel (kOld) == defaultTrackMidiChannel (kOld));
    CHECK (project.pattern (1, 2).tracks[kNew] == old.pattern (1, 2).tracks[kOld]);
    CHECK (project.pattern (1, 2).tracks[kOld] == model::TrackPattern {});
    CHECK (project.part (2, 1).track (kNew) == old.part (2, 1).track (kOld));
    CHECK (project.part (2, 1).track (kOld) == model::TrackSound {});
    CHECK (project.part (2, 1).scene (4).find (kNew, model::ParamId::Pan) != nullptr);
    CHECK_FALSE (project.part (2, 1).scene (4).usesTrack (kOld));

    // Un fichier d'aujourd'hui garde T10 à sa place.
    const auto current = model::loadProject (model::saveProject (old));
    REQUIRE (current.ok());
    CHECK (current.project == old);
}
