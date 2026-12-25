#include <catch2/catch_test_macros.hpp>

#include <decatrack/core/model/ProjectSerializer.h>
#include <decatrack/core/serial/ByteStream.h>

#include <cstdint>
#include <vector>

using namespace decatrack;
using namespace decatrack::model;
using serial::ByteWriter;
using serial::makeTag;

namespace
{
    // Générateur pseudo-aléatoire déterministe (même projet à chaque exécution).
    struct Lcg
    {
        std::uint32_t state = 12345u;

        std::uint32_t next() noexcept { return state = state * 1664525u + 1013904223u; }
        int below (int n) noexcept { return static_cast<int> ((next() >> 8) % static_cast<std::uint32_t> (n)); }
        float unit() noexcept { return static_cast<float> (next() >> 8) / 16777216.0f; }
    };

    // Projet chargé de données dans tous les recoins du modèle.
    Project makeRichProject()
    {
        Project project;
        Lcg rng;

        project.name = "Demo \xc3\xa9t\xc3\xa9"; // « Demo été » en UTF-8
        project.setTempo (123.456);

        for (int t = 0; t < kNumTracks; ++t)
            project.setTrackMidiChannel (t, 1 + rng.below (kNumMidiChannels));

        for (int b = 0; b < kNumBanks; b += 3)
        {
            for (int p = 0; p < kPatternsPerBank; p += 2)
            {
                auto& pattern = project.editPattern (b, p);
                pattern.setLength (1 + rng.below (kMaxSteps));
                pattern.setPartIndex (rng.below (kPartsPerBank));

                for (int n = 0; n < 40; ++n)
                {
                    auto& step = pattern.step (rng.below (kNumTracks), rng.below (kMaxSteps));
                    step.trig = static_cast<TrigType> (rng.below (kNumTrigTypes));

                    if (rng.below (2) == 0)
                    {
                        const auto id = static_cast<ParamId> (rng.below (kNumTrackParams));
                        const auto& info = paramInfo (id);
                        step.setLock (id, info.minValue + rng.unit() * (info.maxValue - info.minValue));
                    }

                    if (rng.below (3) == 0) // module 2.2
                    {
                        step.condition = conditionChoice (rng.below (numConditionChoices()));
                        step.setMicroTiming (rng.below (2 * kMaxMicroTiming + 1) - kMaxMicroTiming);
                    }
                }
            }

            for (int p = 0; p < kPartsPerBank; ++p)
            {
                auto& sound = project.editPart (b, p).track (rng.below (kNumTracks));
                sound.machine = static_cast<MachineType> (rng.below (kNumMachineTypes));
                sound.sampleSlot = rng.below (128);
                sound.setParam (ParamId::Pitch, -12.0f + rng.unit() * 24.0f);
                sound.setParam (ParamId::Volume, rng.unit());
            }
        }

        return project;
    }

    std::vector<std::uint8_t> header (std::uint32_t version)
    {
        std::vector<std::uint8_t> bytes;
        ByteWriter w (bytes);
        w.u32 (makeTag ('D', 'T', 'P', 'J'));
        w.u32 (version);
        return bytes;
    }
}

TEST_CASE ("Save then load gives an identical project", "[core][model][serial]")
{
    const Project original = makeRichProject();
    REQUIRE_FALSE (original == Project());

    const auto bytes = saveProject (original);
    const auto loaded = loadProject (bytes);

    REQUIRE (loaded.ok());
    CHECK (loaded.fileVersion == kProjectFormatVersion);
    CHECK (loaded.project == original);

    // Deuxième aller-retour : mêmes octets.
    CHECK (saveProject (loaded.project) == bytes);
}

TEST_CASE ("Default project round trip is identical and compact", "[core][model][serial]")
{
    const Project original;
    const auto bytes = saveProject (original);

    CHECK (bytes.size() < 512);

    const auto loaded = loadProject (bytes);
    REQUIRE (loaded.ok());
    CHECK (loaded.project == original);
}

TEST_CASE ("Saving is deterministic", "[core][model][serial]")
{
    CHECK (saveProject (makeRichProject()) == saveProject (makeRichProject()));
}

TEST_CASE ("Missing chunks keep default values", "[core][model][serial]")
{
    // Fichier minimal comme en écrirait une version qui ne connaissait que le tempo et un trig.
    auto bytes = header (1);
    ByteWriter w (bytes);

    const auto tempo = w.beginChunk (makeTag ('T', 'M', 'P', 'O'));
    w.f64 (98.0);
    w.endChunk (tempo);

    const auto bank = w.beginChunk (makeTag ('B', 'A', 'N', 'K'));
    w.u8 (4);
    const auto pattern = w.beginChunk (makeTag ('P', 'A', 'T', 'N'));
    w.u8 (7);
    const auto track = w.beginChunk (makeTag ('P', 'T', 'R', 'K'));
    w.u8 (2);
    const auto step = w.beginChunk (makeTag ('S', 'T', 'E', 'P'));
    w.u8 (9);
    const auto trig = w.beginChunk (makeTag ('T', 'R', 'I', 'G'));
    w.u8 (static_cast<std::uint8_t> (TrigType::Sample));
    w.endChunk (trig);
    w.endChunk (step);
    w.endChunk (track);
    w.endChunk (pattern);
    w.endChunk (bank);

    const auto loaded = loadProject (bytes);
    REQUIRE (loaded.ok());

    Project expected;
    expected.setTempo (98.0);
    expected.editPattern (4, 7).step (2, 9).trig = TrigType::Sample;

    CHECK (loaded.project == expected);
    CHECK (loaded.project.pattern (4, 7).length == kDefaultPatternLength);
    CHECK (loaded.project.trackMidiChannel (0) == defaultTrackMidiChannel (0));
}

TEST_CASE ("Unknown chunks and out of range indices are skipped", "[core][model][serial]")
{
    Project original;
    original.name = "Tolerant";
    original.editPattern (0, 1).step (0, 0).trig = TrigType::Lock;

    auto bytes = saveProject (original);
    ByteWriter w (bytes);

    // Chunk d'une version future, avec un contenu imbriqué quelconque.
    const auto future = w.beginChunk (makeTag ('F', 'U', 'T', 'R'));
    w.u32 (0xdeadbeef);
    w.string ("ignored");
    w.endChunk (future);

    // Piste inexistante dans ce build (ex. fichier venu d'une version à plus de pistes).
    const auto track = w.beginChunk (makeTag ('T', 'R', 'C', 'K'));
    w.u8 (static_cast<std::uint8_t> (kNumTracks + 3));
    const auto midi = w.beginChunk (makeTag ('M', 'I', 'D', 'I'));
    w.u8 (5);
    w.endChunk (midi);
    w.endChunk (track);

    // Bank inexistante.
    const auto bank = w.beginChunk (makeTag ('B', 'A', 'N', 'K'));
    w.u8 (static_cast<std::uint8_t> (kNumBanks + 1));
    const auto pattern = w.beginChunk (makeTag ('P', 'A', 'T', 'N'));
    w.u8 (0);
    w.endChunk (pattern);
    w.endChunk (bank);

    const auto loaded = loadProject (bytes);
    REQUIRE (loaded.ok());
    CHECK (loaded.project == original);
}

TEST_CASE ("Newer format version is refused", "[core][model][serial]")
{
    const auto loaded = loadProject (header (kProjectFormatVersion + 1));
    CHECK (loaded.error == LoadError::NewerVersion);
    CHECK (loaded.project == Project());
}

TEST_CASE ("Foreign data is not a project", "[core][model][serial]")
{
    const std::vector<std::uint8_t> text { 'h', 'e', 'l', 'l', 'o', ' ', 'w', 'o', 'r', 'l', 'd' };
    CHECK (loadProject (text).error == LoadError::NotAProject);
    CHECK (loadProject ({}).error == LoadError::NotAProject);
}

TEST_CASE ("Every truncation of a saved project fails cleanly", "[core][model][serial]")
{
    const auto bytes = saveProject (makeRichProject());

    // Une coupure au milieu d'un chunk est détectée ; une coupure pile entre deux chunks
    // donne un projet partiel valide. Dans les deux cas : pas de plantage.
    int corrupt = 0;

    for (std::size_t size = 8; size < bytes.size(); size += 7)
    {
        const auto loaded = loadProject (std::span (bytes.data(), size));

        if (! loaded.ok())
        {
            CHECK (loaded.error == LoadError::Corrupt);
            ++corrupt;
        }
    }

    CHECK (corrupt > 0);
    CHECK (loadProject (std::span (bytes.data(), 6)).error == LoadError::Corrupt);
}
