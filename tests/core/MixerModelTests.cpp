#include <catch2/catch_test_macros.hpp>

#include <decatrack/core/model/Project.h>
#include <decatrack/core/model/ProjectSerializer.h>

#include <algorithm>
#include <cmath>
#include <string_view>

using namespace decatrack;
using namespace decatrack::model;

namespace
{
    bool containsTag (const std::vector<std::uint8_t>& bytes, std::string_view tag)
    {
        // Le tag est écrit dans un ordre d'octets ou l'autre : on cherche les deux.
        const std::string reversed (tag.rbegin(), tag.rend());

        for (const std::string_view needle : { tag, std::string_view (reversed) })
            if (std::search (bytes.begin(), bytes.end(), needle.begin(), needle.end()) != bytes.end())
                return true;

        return false;
    }
}

TEST_CASE ("Track mix settings are clamped", "[core][model][mix]")
{
    Project project;
    project.setTrackMix (0, { .levelDb = 40.0f, .balance = -3.0f });
    CHECK (project.trackMix (0).levelDb == kMixLevelMaxDb);
    CHECK (project.trackMix (0).balance == -1.0f);

    project.setTrackMix (1, { .levelDb = -500.0f, .balance = std::nanf ("") });
    CHECK (project.trackMix (1).levelDb == kMixLevelMinDb);
    CHECK (project.trackMix (1).balance == 0.0f);

    TrackMix invalid;
    invalid.routing = static_cast<TrackRouting> (77);
    invalid.tap = static_cast<SeparateTap> (9);
    project.setTrackMix (2, invalid);
    CHECK (project.trackMix (2).routing == TrackRouting::Auto);
    CHECK (project.trackMix (2).tap == SeparateTap::PostFader);

    project.setTrackMix (kNumTracks, { .mute = true }); // piste inexistante : ignorée
    project.setTrackMix (-1, { .mute = true });

    project.setMasterLevel (std::nanf (""));
    CHECK (project.masterLevelDb == kMixLevelMinDb);
    project.setMasterLevel (2.5f);
    CHECK (project.masterLevelDb == 2.5f);

    const TrackMix defaults;
    CHECK (defaults.levelDb == 0.0f);
    CHECK (defaults.balance == 0.0f);
    CHECK_FALSE (defaults.mute);
    CHECK_FALSE (defaults.solo);
    CHECK (defaults.routing == TrackRouting::Auto);
    CHECK (defaults.tap == SeparateTap::PostFader);
}

TEST_CASE ("Mixer settings survive save and load", "[core][model][serial][mix]")
{
    Project project;
    project.setMasterLevel (-4.5f);
    project.setTrackMix (0, { .levelDb = -12.25f, .balance = 0.3f, .mute = true });
    project.setTrackMix (3, { .solo = true, .routing = TrackRouting::Separate, .tap = SeparateTap::PreFader });
    project.setTrackMix (kNumTracks - 1, { .levelDb = kMixLevelMinDb, .routing = TrackRouting::Both });

    const auto bytes = saveProject (project);
    const auto loaded = loadProject (bytes);

    REQUIRE (loaded.ok());
    CHECK (loaded.project == project);
    CHECK (saveProject (loaded.project) == bytes);
}

TEST_CASE ("Default mixer settings add nothing to saved projects", "[core][model][serial][mix]")
{
    const auto bytes = saveProject (Project {});

    for (const auto tag : { "MSTR", "MLVL", "MBAL", "MUTE", "SOLO", "ROUT", "MTAP" })
        CHECK_FALSE (containsTag (bytes, tag));

    Project changed;
    changed.setTrackMix (2, { .mute = true });
    const auto changedBytes = saveProject (changed);
    CHECK (containsTag (changedBytes, "MUTE"));
    CHECK_FALSE (containsTag (changedBytes, "MLVL"));

    // Projet sans chunk de mixeur (fichier d'avant le module 1.4) : réglages par défaut.
    const auto loaded = loadProject (bytes);
    REQUIRE (loaded.ok());

    for (int t = 0; t < kNumTracks; ++t)
        CHECK (loaded.project.trackMix (t) == TrackMix {});

    CHECK (loaded.project.masterLevelDb == 0.0f);
}
