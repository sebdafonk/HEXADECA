#include <decatrack/core/external/RexFile.h>
#include <decatrack/core/session/RexImport.h>
#include <decatrack/core/session/SampleSettingsFile.h>
#include <decatrack/core/session/SlotEditing.h>

#include "../support/SamplerTestSupport.h"
#include "../support/AudioFileBuilder.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>

using namespace decatrack;

namespace
{
    // Boucle de test du domaine public (VelociLoops) : 120 BPM, une mesure, stéréo 16 bits, 10 slices.
    std::vector<std::uint8_t> loopBytes()
    {
        std::ifstream stream (std::filesystem::path (DECATRACK_TEST_DATA) / "rex" / "120Stereo.rx2", std::ios::binary);
        return { std::istreambuf_iterator<char> (stream), std::istreambuf_iterator<char>() };
    }

    std::uint64_t hashOf (const std::vector<std::int32_t>& values)
    {
        std::uint64_t hash = 1469598103934665603ull;

        for (const auto v : values)
            hash = (hash ^ static_cast<std::uint32_t> (v)) * 1099511628211ull;

        return hash;
    }

    session::RexLoopInfo grid (int quarters, std::vector<std::int64_t> starts, std::int64_t frames)
    {
        session::RexLoopInfo loop;
        loop.quarters = quarters;
        loop.frames = frames;
        loop.muted.assign (starts.size(), false);
        loop.starts = std::move (starts);
        return loop;
    }
}

TEST_CASE ("REX2 decode : format, audio et slices", "[rex]")
{
    external::RexLoop loop;
    std::string error;
    REQUIRE (external::decodeRex (loopBytes(), loop, error));

    CHECK (loop.channels == 2);
    CHECK (loop.sampleRate == 44100);
    CHECK (loop.bitDepth == 16);
    CHECK (loop.frames() == 88200);
    CHECK (loop.quarters == 4.0);
    CHECK (loop.bpm() == Catch::Approx (120.0));
    REQUIRE (loop.slices.size() == 10);
    CHECK (loop.slices.front().start == 0);
    INFO ("empreinte " << hashOf (loop.pcm));
    CHECK (hashOf (loop.pcm) == 14523584952456575971ull); // identique au décodage de VelociLoops
}

TEST_CASE ("REX2 tempo : celui du fichier quand la duree le contredit", "[rex]")
{
    auto bytes = loopBytes(); // 120 BPM d'après la durée
    const std::string name = "GLOB";
    const auto glob = std::search (bytes.begin(), bytes.end(), name.begin(), name.end()) - bytes.begin() + 8;

    const auto tempoWith = [&] (std::uint32_t thousandths)
    {
        for (int i = 0; i < 4; ++i)
            bytes[static_cast<std::size_t> (glob + 16 + i)] = static_cast<std::uint8_t> (thousandths >> (24 - 8 * i));

        external::RexLoop loop;
        std::string error;
        REQUIRE (external::decodeRex (bytes, loop, error));
        return loop.bpm();
    };

    CHECK (tempoWith (340000) == Catch::Approx (340.0)); // près de trois fois la durée
    CHECK (tempoWith (200000) == Catch::Approx (120.0)); // écart plus petit : la durée
    CHECK (tempoWith (40000) == Catch::Approx (40.0));
    CHECK (tempoWith (0) == Catch::Approx (120.0));
}

TEST_CASE ("REX2 abime : refuse sans planter", "[rex]")
{
    const auto whole = loopBytes();
    external::RexLoop loop;
    std::string error;

    for (const std::size_t size : { std::size_t { 0 }, std::size_t { 11 }, std::size_t { 200 }, whole.size() / 2 })
        CHECK_FALSE (external::decodeRex (std::span (whole).first (size), loop, error));

    auto wrong = whole;
    wrong[0] = 'X';
    CHECK_FALSE (external::decodeRex (wrong, loop, error));
    CHECK_FALSE (error.empty());
}

TEST_CASE ("REX2 conversion : WAV et ot a cote, repris par le slot", "[rex]")
{
    test::TempDir dir ("rex");
    const auto rex = session::utf8FromPath (dir.write ("boucle.rx2", loopBytes()));
    CHECK (session::isRexFile (rex));
    CHECK_FALSE (session::isRexFile ("boucle.wav"));

    session::RexLoopInfo loop;
    std::string error;
    REQUIRE (session::convertRexFile (rex, loop, error));
    CHECK (std::filesystem::exists (dir.path() / "boucle.wav"));
    CHECK (std::filesystem::exists (dir.path() / "boucle.ot"));

    model::Project project;
    const int slot = session::assignFlexSample (project, {}, 0, loop.wavFile);
    REQUIRE (slot >= 0);
    const auto& setup = project.sampleSetup (model::MachineType::Flex, slot);
    CHECK (setup.points.size() == 10);
    CHECK (setup.bpm == Catch::Approx (120.0f).margin (0.05f));
    CHECK (model::frameOfFraction (loop.frames, setup.points[3].start) == loop.starts[3]);

    // Le meme fichier : memes noms. Un autre WAV de ce nom n'est pas ecrase.
    session::RexLoopInfo again;
    REQUIRE (session::convertRexFile (rex, again, error));
    CHECK (again.wavFile == loop.wavFile);
    dir.write ("boucle.wav", { 1, 2, 3 });
    REQUIRE (session::convertRexFile (rex, again, error));
    CHECK (std::filesystem::exists (dir.path() / "boucle rex 01.wav"));
    CHECK (std::filesystem::file_size (dir.path() / "boucle.wav") == 3);
}

TEST_CASE ("REX2 trigs : swing en micro timing, pas partage, slice coupee", "[rex]")
{
    // 2 noires = 8 doubles-croches de 100 trames.
    auto loop = grid (2, { 0, 233, 400, 420, 600 }, 800);
    loop.muted[4] = true;
    session::RexPlacement placement;
    REQUIRE (session::planRexTrigs (loop, placement));

    CHECK (placement.steps == 8);
    CHECK (placement.scale == model::PatternScale::One);
    REQUIRE (placement.trigs.size() == 3);
    CHECK (placement.trigs[1].step == 2);
    CHECK (placement.trigs[1].microTiming == 8);
    CHECK (placement.trigs[2].slice == 3);
    CHECK (placement.trigs[2].count == 2);
}

TEST_CASE ("REX2 trigs : boucles longues en croches ou plus", "[rex]")
{
    session::RexPlacement placement;
    REQUIRE (session::planRexTrigs (grid (16, { 0 }, 1000), placement));
    CHECK (placement.steps == 64);
    CHECK (placement.scale == model::PatternScale::One);

    REQUIRE (session::planRexTrigs (grid (32, { 0 }, 1000), placement));
    CHECK (placement.steps == 64);
    CHECK (placement.scale == model::PatternScale::Half);

    CHECK_FALSE (session::planRexTrigs (grid (200, { 0 }, 1000), placement));
}

TEST_CASE ("REX2 pose des trigs : pattern vide ou deja rempli", "[rex]")
{
    model::Project project;
    project.editPattern (0, 0).setSwing (62);
    session::RexPlacement placement;
    placement.steps = 32;
    placement.trigs = { { 0, 0, 1, 1 }, { 7, 8, 2, 2 } };

    session::applyRexTrigs (project, {}, 2, placement);
    const auto& pattern = project.pattern (0, 0);
    CHECK (pattern.length == 32);
    CHECK (pattern.trackSwing (2) == model::kMinSwing);
    CHECK (pattern.step (2, 7).microTiming == 8);
    REQUIRE (pattern.step (2, 7).findLock (model::ParamId::SliceCount) != nullptr);
    CHECK (pattern.step (2, 0).findLock (model::ParamId::SliceCount) == nullptr);
    CHECK (session::trackHasTrigs (project, {}, 2));

    // Une autre piste remplie : la longueur du pattern ne bouge plus.
    placement.steps = 16;
    session::applyRexTrigs (project, {}, 3, placement);
    CHECK (project.pattern (0, 0).length == 32);
    CHECK (project.pattern (0, 0).trackLength (3) == 16);

    session::prepareRexTrack (project, {}, 2);
    CHECK (project.part (0, 0).track (2).param (model::ParamId::Slice) == 1.0f);
    CHECK (project.part (0, 0).track (2).param (model::ParamId::Gate) == 64.0f);
}

TEST_CASE ("REX2 rendu : les trigs rejouent la boucle", "[rex]")
{
    external::RexLoop source;
    std::string error;
    REQUIRE (external::decodeRex (loopBytes(), source, error));
    render::MultiChannelBuffer audio (2, source.frames());

    for (std::int64_t f = 0; f < source.frames(); ++f)
        for (int c = 0; c < 2; ++c)
            audio.channel (c)[f] = static_cast<float> (source.pcm[static_cast<std::size_t> (f * 2 + c)]) / 32768.0f;

    test::TempDir dir ("rex_render");
    session::RexLoopInfo loop;
    REQUIRE (session::convertRexFile (session::utf8FromPath (dir.write ("boucle.rx2", loopBytes())), loop, error));

    test::VoiceSampleFixture fixture ("rex_render_slot", audio, 44100);
    model::Project project;
    project.setSampleSetup (model::MachineType::Flex, 0, session::initialSampleSetup (loop.wavFile));
    project.editPart (0, 0).track (0).sampleSlot = 0;

    // Référence : la boucle entière, un seul trig ; puis la même découpée, un trig par slice.
    auto whole = project;
    whole.editPart (0, 0).track (0).setParam (model::ParamId::Gate, 64.0f);
    whole.editPattern (0, 0).step (0, 0).trig = model::TrigType::Sample;

    auto sliced = project;
    session::RexPlacement placement;
    REQUIRE (session::planRexTrigs (loop, placement));
    session::prepareRexTrack (sliced, {}, 0);
    session::applyRexTrigs (sliced, {}, 0, placement);

    const auto expected = test::renderSamplerProject (whole, fixture, { 512 }, 1.9);
    const auto played = test::renderSamplerProject (sliced, fixture, { 512 }, 1.9);

    // Enveloppes par tranches de 10 ms : mêmes frappes aux mêmes instants.
    double cross = 0.0, a = 0.0, b = 0.0;

    for (std::int64_t start = 0; start + 480 <= expected.numFrames(); start += 480)
    {
        double x = 0.0, y = 0.0;

        for (std::int64_t f = start; f < start + 480; ++f)
        {
            x += std::abs (static_cast<double> (expected.sample (0, f)));
            y += std::abs (static_cast<double> (played.sample (0, f)));
        }

        cross += x * y;
        a += x * x;
        b += y * y;
    }

    REQUIRE (a > 0.0);
    INFO ("trigs " << placement.trigs.size() << ", ressemblance " << cross / std::sqrt (a * b));
    CHECK (cross / std::sqrt (a * b) > 0.98);
}
