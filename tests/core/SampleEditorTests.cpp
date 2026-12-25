#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "VoiceTestSupport.h"

#include <decatrack/core/model/ProjectSerializer.h>
#include <decatrack/core/render/SamplerProcessor.h>
#include <decatrack/core/session/SampleAttributes.h>
#include <decatrack/core/session/SampleEdit.h>
#include <decatrack/core/session/SampleSaving.h>
#include <decatrack/core/session/SampleSettingsFile.h>
#include <decatrack/core/voice/GrainStretch.h>

using namespace decatrack;
using Catch::Matchers::WithinAbs;

namespace
{
    model::SampleSetup attributed()
    {
        model::SampleSetup s;
        s.bpm = 120.0f;
        s.gainDb = 6.0f;
        s.loopMode = model::LoopMode::PingPong;
        s.stretchMode = model::StretchMode::Beat;
        s.trimStart = 0.25f;
        s.trimEnd = 0.75f;
        s.loopPoint = 0.5f;
        s.trigQuant = 9;
        return s;
    }

    voice::NoteParams plainNote()
    {
        voice::NoteParams p;
        p.pan = -1.0f;
        p.volume = 1.0f;
        p.releaseMs = 0.0;
        return p;
    }
}

TEST_CASE ("Sample attributes are bounded and default setups stay default", "[core][sampleeditor]")
{
    CHECK (model::SampleSetup {}.isDefault());

    model::SampleSetup s;
    s.gainDb = 99.0f;
    s.trimStart = 0.9f;
    s.trimEnd = 0.1f;
    s.loopPoint = 5.0f;
    s.trigQuant = 77;
    const auto n = model::normaliseSetup (s);
    CHECK (n.gainDb == model::kMaxSampleGainDb);
    CHECK (n.trimStart == 0.9f);
    CHECK (n.trimEnd > n.trimStart);
    CHECK (n.loopPoint < 0.0f);
    CHECK (n.trigQuant == model::kTrigQuantDirect);
    CHECK (! n.isDefault());

    s = {};
    s.gainDb = std::nanf ("");
    CHECK (model::normaliseSetup (s).gainDb == 0.0f);
}

TEST_CASE ("Sample attributes survive the project file", "[core][sampleeditor]")
{
    model::Project p;
    p.setFlexSample (4, "kick.wav");
    auto setup = model::makeSampleSetup (4, 100.0f);
    model::copyAttributes (attributed(), setup);
    p.setSampleSetup (model::MachineType::Flex, 4, setup);

    const auto loaded = model::loadProject (model::saveProject (p));
    REQUIRE (loaded.ok());
    CHECK (loaded.project.sampleSetup (model::MachineType::Flex, 4) == p.sampleSetup (model::MachineType::Flex, 4));
    CHECK (loaded.project.sampleSetup (model::MachineType::Flex, 4).gainDb == 6.0f);
    CHECK (loaded.project.sampleSetup (model::MachineType::Flex, 4).slices == 4);

    // Sans attribut, aucun chunk de plus : un projet par défaut garde ses octets.
    model::Project plain;
    plain.setFlexSample (4, "kick.wav");
    plain.setSampleSetup (model::MachineType::Flex, 4, model::makeSampleSetup (4, 100.0f));
    const auto bytes = model::saveProject (plain);
    CHECK (std::string (bytes.begin(), bytes.end()).find ("SATR") == std::string::npos);
}

TEST_CASE ("Sample settings file round trips and refuses damaged data", "[core][sampleeditor]")
{
    auto setup = model::makeSampleSetup (0, 0.0f);
    model::copyAttributes (attributed(), setup);
    setup.bpm = 120.0f;
    setup.points = { { 0.0f, 0.25f, -1.0f, false, 1.0f }, { 0.5f, 0.75f, 0.6f, false, 1.0f } };
    setup.slices = 2;
    setup = model::normaliseSetup (setup);

    const auto bytes = session::encodeSampleSettings (setup, 100000, 2.0);
    REQUIRE (bytes.size() == session::kSettingsFileBytes);
    CHECK (std::string (bytes.begin(), bytes.begin() + 4) == "FORM");

    model::SampleSetup read;
    REQUIRE (session::decodeSampleSettings (bytes, 100000, read));
    CHECK (read.bpm == 120.0f);
    CHECK (read.gainDb == 6.0f);
    CHECK (read.loopMode == model::LoopMode::PingPong);
    CHECK (read.stretchMode == model::StretchMode::Beat);
    CHECK (read.trigQuant == 9);
    CHECK_THAT (read.trimStart, WithinAbs (0.25, 1e-5));
    CHECK_THAT (read.trimEnd, WithinAbs (0.75, 1e-5));
    CHECK_THAT (read.loopPoint, WithinAbs (0.5, 1e-5));
    REQUIRE (read.points.size() == 2);
    CHECK_THAT (read.points[1].loop, WithinAbs (0.6, 1e-5));
    CHECK (read.points[0].loop < 0.0f);

    auto broken = bytes;
    broken[0x40] ^= 1; // somme de contrôle
    CHECK (! session::decodeSampleSettings (broken, 100000, read));
    CHECK (! session::decodeSampleSettings (std::span<const std::uint8_t> (bytes.data(), 100), 100000, read));
    CHECK (session::settingsPathFor ("C:/s/loop 120.wav").filename() == "loop 120.ot");
}

TEST_CASE ("Sample audio edits act on the selection only", "[core][sampleeditor]")
{
    auto audio = test::makeRamp (2, 1000);
    const auto range = session::rangeOf (audio, 0.25f, 0.5f);
    REQUIRE (range.first == 250);
    REQUIRE (range.last == 500);

    session::reverseRange (audio, range);
    CHECK (audio.channel (0)[250] == test::makeRamp (2, 1000).channel (0)[499]);
    CHECK (audio.channel (0)[600] == test::makeRamp (2, 1000).channel (0)[600]);

    auto faded = test::makeConstant (1, 100, 1.0f);
    session::fadeInRange (faded, { 0, 50 });
    session::fadeOutRange (faded, { 50, 100 });
    CHECK (faded.channel (0)[0] == 0.0f);
    CHECK (faded.channel (0)[49] > 0.9f);
    CHECK (faded.channel (0)[50] > 0.9f);
    CHECK (faded.channel (0)[99] == 0.0f);

    auto quiet = test::makeConstant (2, 100, 0.25f);
    REQUIRE (session::normaliseRange (quiet, { 10, 20 }));
    CHECK (quiet.channel (1)[15] == 1.0f);
    CHECK (quiet.channel (1)[5] == 0.25f);
    CHECK (! session::normaliseRange (quiet, { 0, 0 }));

    session::gainRange (quiet, { 0, 5 }, 2.0f);
    CHECK (quiet.channel (0)[2] == 0.5f);

    render::MultiChannelBuffer out;
    session::FrameRange kept;
    CHECK (session::deleteAtEdge (test::makeRamp (1, 100), { 0, 30 }, out, kept));
    CHECK (out.numFrames() == 70);
    CHECK (kept.first == 30);
    CHECK (session::deleteAtEdge (test::makeRamp (1, 100), { 80, 100 }, out, kept));
    CHECK (out.numFrames() == 80);
    CHECK (! session::deleteAtEdge (test::makeRamp (1, 100), { 40, 60 }, out, kept)); // milieu
    CHECK (! session::deleteAtEdge (test::makeRamp (1, 100), { 0, 100 }, out, kept)); // tout

    CHECK (session::extractRange (test::makeRamp (2, 100), { 10, 30 }).numFrames() == 20);
}

TEST_CASE ("Cropping a sample moves its slices inside the kept part", "[core][sampleeditor]")
{
    auto setup = model::makeSampleSetup (4, 120.0f);
    setup.gainDb = 3.0f;
    setup.trimStart = 0.1f;

    const auto cropped = session::cropSetup (setup, 0.25f, 0.75f);
    REQUIRE (cropped.points.size() == 2);
    CHECK_THAT (cropped.points[0].start, WithinAbs (0.0, 1e-6));
    CHECK_THAT (cropped.points[0].end, WithinAbs (0.5, 1e-6));
    CHECK_THAT (cropped.points[1].end, WithinAbs (1.0, 1e-6));
    CHECK (cropped.gainDb == 3.0f);
    CHECK (cropped.bpm == 120.0f);
    CHECK (! cropped.hasTrim());
}

TEST_CASE ("Tempo, trim length and loop length stay linked", "[core][sampleeditor]")
{
    model::SampleSetup s;
    s.bpm = 120.0f;
    CHECK_THAT (session::trimBars (s, 8.0), WithinAbs (4.0, 1e-4)); // 8 s à 120 BPM = 16 noires = 4 mesures

    s.trimEnd = 0.5f;
    CHECK_THAT (session::trimBars (s, 8.0), WithinAbs (2.0, 1e-4));

    session::setTrimBars (s, 4.0f, 8.0); // même moitié du sample, deux fois plus de mesures : tempo x2
    CHECK_THAT (s.bpm, WithinAbs (240.0, 1e-3));

    s.loopPoint = 0.25f;
    CHECK_THAT (session::loopBars (s, 8.0), WithinAbs (1.0 * 240.0 / 120.0 * 0.25 * 8.0 / 2.0 * 0.5 * 2.0, 0.5)); // positive et finie
    CHECK (session::loopBars (s, 8.0) > 0.0f);

    model::SampleSetup before;
    before.bpm = 100.0f;
    before.trimEnd = 1.0f;
    auto after = before;
    after.trimEnd = 0.5f;
    session::keepPriority (after, before, session::TempoPriority::Tempo, 12.0);
    CHECK (after.bpm == 100.0f);
    session::keepPriority (after, before, session::TempoPriority::TrimLength, 12.0);
    CHECK_THAT (session::trimBars (after, 12.0), WithinAbs (session::trimBars (before, 12.0), 1e-3));
}

TEST_CASE ("Tempo is guessed from the file name or the duration", "[core][sampleeditor]")
{
    CHECK (session::guessTempo (480000, 48000.0, "EQ-C03 02 Full Loop 115.wav") == 115.0f);
    CHECK (session::guessTempo (480000, 48000.0, "break 70.wav") == 70.0f);
    CHECK (session::guessTempo (48000 * 8, 48000.0, "loop.wav") == 120.0f); // 8 s = 4 mesures
    CHECK (session::guessTempo (48000 * 16, 48000.0, "loop.wav") == 120.0f); // 8 mesures
    CHECK (session::guessTempo (4800, 48000.0, "kick.wav") == 0.0f);        // trop court
}

TEST_CASE ("Edited samples are written next to the original", "[core][sampleeditor]")
{
    test::TempDir dir ("sample_saving");
    const auto first = session::freeSiblingPath (dir.path() / "loop.wav", "edit");
    CHECK (first.filename() == "loop edit 01.wav");
    REQUIRE (session::saveSampleFile (first, test::makeRamp (2, 500), 44100.0));
    CHECK (session::freeSiblingPath (dir.path() / "loop.wav", "edit").filename() == "loop edit 02.wav");
    CHECK (! session::saveSampleFile (first, render::MultiChannelBuffer(), 44100.0));
}
