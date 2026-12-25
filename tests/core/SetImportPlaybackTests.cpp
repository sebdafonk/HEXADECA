#include "AudioFileBuilder.h"
#include "SetProjectBuilder.h"

#include <decatrack/core/external/SetImport.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <filesystem>

// Import : réglages de lecture de la page SETUP (LOOP, TSTR, RATE) et STRT / LEN hors mode SLICE (lot 1a des écarts).
using namespace decatrack;
using Catch::Approx;
using model::ParamId;

namespace
{
    struct Folder
    {
        test::TempDir dir { "set-import-playback" };
        std::filesystem::path project = dir.path() / "PROJET";

        Folder()
        {
            std::filesystem::create_directories (project);
            dir.write ("PROJET/project.work", test::setProjectText (false, "", ""));
        }

        void write (const test::SetBankBuilder& bank) const { dir.write ("PROJET/bank01.work", bank.data()); }
    };

    // Pattern 2 (part 2) : trois pistes Flex avec un trig.
    test::SetBankBuilder flexBank()
    {
        test::SetBankBuilder bank;
        bank.at (bank.tail (1) + 7) = 1; // part 2

        for (int t = 0; t < 3; ++t)
        {
            bank.trig (1, t, 0);
            bank.at (bank.part (1) + 0x2b + static_cast<std::size_t> (t)) = 1; // Flex
        }

        return bank;
    }

    // Octet n de la page SETUP (0 LOOP, 1 SLIC, 2 LEN, 3 RATE, 4 TSTR) de la machine Flex de la piste t.
    std::size_t setupByte (const test::SetBankBuilder& bank, int t, std::size_t n)
    {
        return bank.part (1) + 0x1e3 + static_cast<std::size_t> (t) * 30 + 6 + n;
    }

    std::size_t mainByte (const test::SetBankBuilder& bank, int t, std::size_t n)
    {
        return bank.part (1) + 0x33 + static_cast<std::size_t> (t) * 30 + 6 + n;
    }
}

TEST_CASE ("SetImport reprend LOOP, TSTR et RATE de la piste", "[import]")
{
    Folder set;
    auto bank = flexBank();
    bank.at (setupByte (bank, 0, 0)) = 2;  // T1 : LOOP ON
    bank.at (setupByte (bank, 0, 4)) = 3;  // TSTR BEAT
    bank.at (setupByte (bank, 0, 3)) = 1;  // RATE : durée seule
    bank.at (setupByte (bank, 1, 0)) = 0;  // T2 : LOOP OFF
    bank.at (setupByte (bank, 1, 4)) = 0;  // TSTR OFF
    bank.at (setupByte (bank, 2, 0)) = 3;  // T3 : LOOP PINGPONG
    bank.at (setupByte (bank, 2, 4)) = 2;  // TSTR NORMAL
    set.write (bank);

    const auto result = external::importProject (set.project);
    REQUIRE (result.ok());
    const auto& part = result.project.part (0, 1);

    CHECK (part.track (0).param (ParamId::Loop) == 1.0f);
    CHECK (part.track (0).param (ParamId::Stretch) == 2.0f);
    CHECK (part.track (0).param (ParamId::RateMode) == 1.0f);
    CHECK (part.track (1).param (ParamId::Loop) == 0.0f);
    CHECK (part.track (1).param (ParamId::Stretch) == 0.0f);
    CHECK (part.track (1).param (ParamId::RateMode) == 0.0f);
    CHECK (part.track (2).param (ParamId::Loop) == 1.0f);
    CHECK (part.track (2).param (ParamId::Stretch) == 1.0f);
    CHECK (result.report.ignored.at ("track loop mode PINGPONG (played as a forward loop)") == 1);
}

TEST_CASE ("SetImport garde AUTO pour LOOP et TSTR aux valeurs d'origine", "[import]")
{
    Folder set;
    set.write (flexBank());

    const auto result = external::importProject (set.project);
    REQUIRE (result.ok());
    const auto& track = result.project.part (0, 1).track (0);

    CHECK (track.param (ParamId::Loop) == 2.0f);
    CHECK (track.param (ParamId::Stretch) == 3.0f);
    CHECK (track.param (ParamId::RateMode) == 0.0f);
    CHECK (track.param (ParamId::Start) == 0.0f);
    CHECK (track.param (ParamId::Length) == 1.0f);
}

TEST_CASE ("SetImport reprend STRT et LEN hors mode SLICE, verrous et scenes compris", "[import]")
{
    Folder set;
    auto bank = flexBank();
    bank.at (setupByte (bank, 0, 2)) = 1;     // T1 : LEN sur TIME
    bank.at (mainByte (bank, 0, 1)) = 64;     // STRT
    bank.at (mainByte (bank, 0, 2)) = 32;     // LEN
    bank.lock (1, 0, 0, 1) = 127;             // pas 1 : STRT au bout
    bank.lock (1, 0, 0, 2) = 127;             // pas 1 : LEN
    bank.at (bank.part (1) + 1643 + 2 * 256 + 1) = 0; // scene 3, T1 : STRT 0
    bank.at (mainByte (bank, 1, 1)) = 127;    // T2 : LEN coupe (OFF) : seul STRT compte
    bank.at (mainByte (bank, 1, 2)) = 50;
    set.write (bank);

    const auto result = external::importProject (set.project);
    REQUIRE (result.ok());
    const auto& part = result.project.part (0, 1);

    CHECK (part.track (0).param (ParamId::Start) == Approx (64.0f / 127.0f));
    CHECK (part.track (0).param (ParamId::Length) == Approx (32.0f / 127.0f));
    CHECK (part.track (1).param (ParamId::Start) == Approx (1.0f));
    CHECK (part.track (1).param (ParamId::Length) == 1.0f);

    const auto& step = result.project.pattern (0, 1).step (0, 0);
    REQUIRE (step.findLock (ParamId::Start) != nullptr);
    CHECK (step.findLock (ParamId::Start)->value == Approx (1.0f));
    REQUIRE (step.findLock (ParamId::Length) != nullptr);
    CHECK (step.findLock (ParamId::Length)->value == Approx (1.0f));
    CHECK (result.project.pattern (0, 1).step (1, 0).findLock (ParamId::Length) == nullptr);

    const auto* scene = part.scene (2).find (0, ParamId::Start);
    REQUIRE (scene != nullptr);
    CHECK (scene->value == 0.0f);
    CHECK (result.report.ignored.count ("playback settings (start, length)") == 0);
    CHECK (result.report.ignored.count ("playback settings (start, length) in slice mode") == 0);
}

TEST_CASE ("SetImport reprend les trigless locks en trigs Lock", "[import]")
{
    Folder set;
    auto bank = flexBank();
    const auto lockOnly = [&] (int t, int step)
    { bank.at (bank.track (1, t) + 0x19 + 7 - static_cast<std::size_t> (step / 8)) |= static_cast<std::uint8_t> (1u << (step % 8)); };

    lockOnly (0, 4);
    bank.lock (1, 0, 4, 0) = 70;   // PTCH
    bank.lock (1, 0, 4, 16) = 127; // BAL
    bank.lock (1, 0, 4, 2) = 90;   // LEN : n'agit qu'au depart d'une note
    bank.lock (1, 0, 4, 31) = 1;   // sample : idem
    lockOnly (0, 8);               // masque sans verrou : rien
    bank.lock (1, 0, 12, 0) = 70;  // verrou sans masque : ignore
    set.write (bank);

    const auto result = external::importProject (set.project);
    REQUIRE (result.ok());
    const auto& pattern = result.project.pattern (0, 1);

    const auto& step = pattern.step (0, 4);
    CHECK (step.trig == model::TrigType::Lock);
    REQUIRE (step.findLock (ParamId::Pitch) != nullptr);
    REQUIRE (step.findLock (ParamId::Pan) != nullptr);
    CHECK (step.findLock (ParamId::Pan)->value == Approx (1.0f));
    CHECK (step.findLock (ParamId::Length) == nullptr);
    CHECK (step.findLock (ParamId::SampleLock) == nullptr);

    CHECK (pattern.step (0, 0).trig == model::TrigType::Sample);
    CHECK (pattern.step (0, 8).trig == model::TrigType::None);
    CHECK (pattern.step (0, 12).trig == model::TrigType::None);
    CHECK (result.report.lockTrigs == 1);
    CHECK (result.report.ignored.at ("p-locks on a step without trig") == 1);
    CHECK (result.report.ignored.at ("trigless lock settings that only act at the start of a note") == 1);
}

TEST_CASE ("SetImport reprend les trigless trigs et les one-shots", "[import][oneshot]")
{
    Folder set;
    auto bank = flexBank();
    const auto mark = [&] (int t, std::size_t mask, int step) // 0x11 : trigless trig, 0x21 : one-shot
    { bank.at (bank.track (1, t) + mask + 7 - static_cast<std::size_t> (step / 8)) |= static_cast<std::uint8_t> (1u << (step % 8)); };

    mark (0, 0x11, 4);
    bank.lock (1, 0, 4, 0) = 70; // PTCH
    mark (0, 0x11, 8);           // sans verrou : un trigless trig quand meme
    mark (0, 0x21, 0);           // sur le trig du pas 1
    set.write (bank);

    const auto result = external::importProject (set.project);
    REQUIRE (result.ok());
    const auto& pattern = result.project.pattern (0, 1);

    CHECK (pattern.step (0, 4).trig == model::TrigType::Trigless);
    CHECK (pattern.step (0, 4).findLock (ParamId::Pitch) != nullptr);
    CHECK (pattern.step (0, 8).trig == model::TrigType::Trigless);
    CHECK (pattern.step (0, 8).locks.empty());
    CHECK (pattern.step (0, 0).trig == model::TrigType::Sample);
    CHECK (pattern.step (0, 0).oneShot);
    CHECK (result.report.triglessTrigs == 2);
    CHECK (result.report.oneShotTrigs == 1);
    CHECK (result.report.lockTrigs == 0);
}

TEST_CASE ("SetImport reprend XVOL des scenes en volume de scene", "[import]")
{
    Folder set;
    auto bank = flexBank();
    const auto scene = [&] (int s, std::size_t index) -> std::uint8_t&
    { return bank.at (bank.part (1) + 1643 + static_cast<std::size_t> (s * 8) * 32 + index); }; // piste T1
    scene (2, 17) = 0;     // scene 3 : XVOL MIN
    scene (3, 15) = 64;    // scene 4 : VOL
    scene (3, 17) = 127;   // XVOL MAX : garde VOL
    scene (4, 15) = 64;    // scene 5 : VOL seul, pour comparer
    set.write (bank);

    const auto result = external::importProject (set.project);
    REQUIRE (result.ok());
    const auto& part = result.project.part (0, 1);

    const auto* mute = part.scene (2).find (0, ParamId::Volume);
    REQUIRE (mute != nullptr);
    CHECK (mute->value == 0.0f);

    const auto* both = part.scene (3).find (0, ParamId::Volume);
    const auto* only = part.scene (4).find (0, ParamId::Volume);
    REQUIRE (both != nullptr);
    REQUIRE (only != nullptr);
    CHECK (both->value == Approx (only->value));
    CHECK (result.report.ignored.at ("scene volume fade (XVOL): linear fade instead of equal power") == 2);
}
