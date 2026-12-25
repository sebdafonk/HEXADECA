#include "AudioFileBuilder.h"
#include "SetProjectBuilder.h"

#include <decatrack/core/external/SetImport.h>
#include <decatrack/core/session/FxMapping.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <filesystem>

// Import : réglages des effets (chorus, flanger, phaser, comp, spatializer, EQ, delay) : lot 1c des écarts.
using namespace decatrack;
using Catch::Approx;
using model::ParamId;

namespace
{
    struct Folder
    {
        test::TempDir dir { "set-import-fx" };
        std::filesystem::path project = dir.path() / "PROJET";

        Folder()
        {
            std::filesystem::create_directories (project);
            dir.write ("PROJET/project.work", test::setProjectText (false, "", ""));
        }

        void write (const test::SetBankBuilder& bank) const { dir.write ("PROJET/bank01.work", bank.data()); }
    };

    // Pattern 2 (part 2) : T1 Flex avec un trig, l'effet `code` en FX1 (slot 0) avec les 6 réglages `values`.
    test::SetBankBuilder fxBank (std::uint8_t code, const std::uint8_t (&values)[6])
    {
        test::SetBankBuilder bank;
        bank.at (bank.tail (1) + 7) = 1; // part 2
        bank.trig (1, 0, 0);
        const auto part = bank.part (1);
        bank.at (part + 0x2b) = 1;       // T1 Flex
        bank.at (part + 9) = code;       // FX1
        std::copy (std::begin (values), std::end (values), &bank.at (part + 0x123 + 12));
        return bank;
    }

    float knob (const model::TrackSound& sound, int k) { return sound.param (model::fxKnobParam (0, k)); }
}

TEST_CASE ("SetImport reprend les reglages du chorus, du flanger, du phaser et du comp", "[import]")
{
    Folder set;
    const std::uint8_t values[6] = { 10, 127, 64, 127, 0, 127 }; // DEL, DEP, SPD, FB, WID, MIX
    set.write (fxBank (18, values));

    const auto result = external::importProject (set.project);
    REQUIRE (result.ok());
    const auto& chorus = result.project.part (0, 1).track (0);

    CHECK (chorus.param (model::fxTypeParam (0)) == static_cast<float> (fx::FxType::Chorus));
    CHECK (knob (chorus, 0) == Approx (1.0f));            // DEPT
    CHECK (knob (chorus, 1) == Approx (64.0f / 127.0f));  // SPD
    CHECK (knob (chorus, 2) == Approx (10.0f / 127.0f));  // DLY
    CHECK (knob (chorus, 3) == Approx (1.0f));            // FB : positif, moitie haute
    CHECK (knob (chorus, 4) == Approx (0.0f));            // WDTH
    CHECK (knob (chorus, 5) == Approx (1.0f));            // MIX
    CHECK (result.report.ignored.count ("effect imported with default settings") == 0);

    Folder comp;
    const std::uint8_t compValues[6] = { 20, 30, 100, 40, 50, 127 }; // ATK, REL, THRS, RAT, GAIN, MIX
    comp.write (fxBank (24, compValues));
    const auto compResult = external::importProject (comp.project);
    REQUIRE (compResult.ok());
    const auto& sound = compResult.project.part (0, 1).track (0);
    CHECK (knob (sound, 0) == Approx (100.0f / 127.0f)); // THR
    CHECK (knob (sound, 1) == Approx (40.0f / 127.0f));  // RAT
    CHECK (knob (sound, 2) == Approx (20.0f / 127.0f));  // ATK
    CHECK (knob (sound, 3) == Approx (30.0f / 127.0f));  // REL
    CHECK (knob (sound, 4) == Approx (50.0f / 127.0f));  // GAIN

    Folder phaser;
    const std::uint8_t phaserValues[6] = { 64, 100, 20, 96, 127, 60 }; // CNTR, DEP, SPD, FB, WID, MIX
    phaser.write (fxBank (16, phaserValues));
    const auto phaserResult = external::importProject (phaser.project);
    REQUIRE (phaserResult.ok());
    const auto& ph = phaserResult.project.part (0, 1).track (0);
    CHECK (knob (ph, 0) == Approx (100.0f / 127.0f)); // DEPT
    CHECK (knob (ph, 2) == Approx (64.0f / 127.0f));  // FREQ (CNTR)
    CHECK (knob (ph, 3) == Approx (96.0f / 127.0f));  // FB bipolaire : meme position
}

TEST_CASE ("SetImport reprend les verrous des reglages d'effets", "[import]")
{
    Folder set;
    const std::uint8_t values[6] = { 64, 64, 64, 64, 64, 0 };
    auto bank = fxBank (17, values);   // flanger en FX1
    bank.lock (1, 0, 0, 18 + 5) = 127; // MIX de l'effet 1
    bank.lock (1, 0, 0, 18 + 1) = 0;   // DEP
    set.write (bank);

    const auto result = external::importProject (set.project);
    REQUIRE (result.ok());
    const auto& step = result.project.pattern (0, 1).step (0, 0);

    REQUIRE (step.findLock (model::fxKnobParam (0, 5)) != nullptr);
    CHECK (step.findLock (model::fxKnobParam (0, 5))->value == Approx (1.0f));
    REQUIRE (step.findLock (model::fxKnobParam (0, 0)) != nullptr);
    CHECK (step.findLock (model::fxKnobParam (0, 0))->value == Approx (0.0f));
}

TEST_CASE ("SetImport reprend l'EQ a deux bandes dans l'EQ a trois bandes", "[import]")
{
    Folder set;
    const std::uint8_t values[6] = { 0, 127, 0, 127, 0, 0 }; // FRQ1 20 Hz, GN1 +max, Q1, FRQ2 20 kHz, GN2 -max, Q2
    auto bank = fxBank (12, values);
    const auto setup = bank.part (1) + 0x2fb + 12;
    bank.at (setup) = 0;     // TYP1 : plateau grave
    bank.at (setup + 3) = 2; // TYP2 : plateau aigu
    set.write (bank);

    const auto result = external::importProject (set.project);
    REQUIRE (result.ok());
    const auto& eq = result.project.part (0, 1).track (0);

    CHECK (eq.param (ParamId::EqLowGain) == Approx (18.0f));
    CHECK (eq.param (ParamId::EqLowFreq) == Approx (20.0f));
    CHECK (eq.param (ParamId::EqHighGain) == Approx (-18.0f));
    CHECK (eq.param (ParamId::EqHighFreq) == Approx (20000.0f));
    CHECK (eq.param (ParamId::EqMidGain) == Approx (0.0f));
    CHECK (eq.param (ParamId::Fx1Type) == static_cast<float> (session::kFx1Eq));
    CHECK (result.report.ignored.count ("EQ effect") == 0);
}

TEST_CASE ("SetImport reprend X, BASE et WDTH du delay", "[import]")
{
    Folder set;
    const std::uint8_t values[6] = { 63, 40, 100, 0, 64, 100 }; // TIME, FB, VOL, BASE, WDTH, SEND
    auto bank = fxBank (8, values);
    bank.at (bank.part (1) + 0x2fb + 12) = 1; // X : ping-pong
    set.write (bank);

    const auto result = external::importProject (set.project);
    REQUIRE (result.ok());
    const auto& delay = result.project.part (0, 1).track (0);

    CHECK (knob (delay, 4) == Approx (1.0f));             // PING
    CHECK (knob (delay, 2) == Approx (64.0f / 127.0f));   // TONE
    CHECK (result.report.ignored.count ("delay: filter and width are not kept") == 0);
    CHECK (result.report.ignored.at ("delay: BASE and WDTH approximated by TONE (the high-pass is not kept)") == 1);
}

TEST_CASE ("SetImport reprend le DJ EQ et le comb filter", "[import]")
{
    Folder set;
    const std::uint8_t values[6] = { 64, 0, 64, 64, 0, 127 }; // LSF, -, HSF, LOWG, MIDG, HIG
    auto bank = fxBank (13, values);
    bank.lock (1, 0, 0, 18 + 3) = 0; // LOWG coupe sur le premier pas
    set.write (bank);

    const auto result = external::importProject (set.project);
    REQUIRE (result.ok());
    const auto& eq = result.project.part (0, 1).track (0);
    CHECK (eq.param (model::fxTypeParam (0)) == static_cast<float> (fx::FxType::DjEq));
    CHECK (knob (eq, 3) == 0.5f); // 64 : 0 dB exactement
    CHECK (knob (eq, 4) == 0.0f);
    CHECK (knob (eq, 5) == Approx (1.0f));
    const auto* lock = result.project.pattern (0, 1).step (0, 0).findLock (model::fxKnobParam (0, 3));
    REQUIRE (lock != nullptr);
    CHECK (lock->value == 0.0f);
    CHECK (result.report.ignored.count ("DJ EQ effect") == 0);

    Folder comb;
    const std::uint8_t combValues[6] = { 26, 64, 127, 96, 127, 0 }; // PTCH, TUNE, LP, FB, MIX
    comb.write (fxBank (19, combValues));
    const auto second = external::importProject (comb.project);
    REQUIRE (second.ok());
    const auto& sound = second.project.part (0, 1).track (0);
    CHECK (sound.param (model::fxTypeParam (0)) == static_cast<float> (fx::FxType::Comb));
    CHECK (knob (sound, 0) == Approx (26.0f / 127.0f));
    CHECK (knob (sound, 1) == 0.5f);                    // TUNE au milieu
    CHECK (knob (sound, 3) == Approx (96.0f / 127.0f)); // FB
    CHECK (knob (sound, 5) == Approx (1.0f));           // MIX
    CHECK (second.report.ignored.count ("comb effect") == 0);
}
