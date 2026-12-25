#include "AudioFileBuilder.h"
#include "SetProjectBuilder.h"

#include <decatrack/core/external/SetImport.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <filesystem>

// Import : machines Thru et Pickup, RECORDING SETUP, page MIXER (2026-12-19).
using namespace decatrack;
using Catch::Approx;
using model::InputSource;
using model::MachineType;
using model::ParamId;

namespace
{
    struct Folder
    {
        test::TempDir dir { "set-import-machines" };
        std::filesystem::path project = dir.path() / "PROJET";

        explicit Folder (const std::string& settings = "")
        {
            std::filesystem::create_directories (project);
            dir.write ("PROJET/project.work", test::setProjectText (false, "", settings));
        }

        void write (const test::SetBankBuilder& bank) const { dir.write ("PROJET/bank01.work", bank.data()); }
    };

    // Pattern 2 (part 2) : T1 Thru, T2 Pickup, T3 Flex avec un trig d'enregistrement.
    test::SetBankBuilder machinesBank()
    {
        test::SetBankBuilder bank;
        bank.trig (1, 0, 0);
        bank.trig (1, 1, 0);
        bank.trig (1, 2, 0);
        bank.at (bank.tail (1) + 7) = 1; // part 2

        const auto part = bank.part (1);
        bank.at (part + 0x2b + 0) = 2;   // T1 Thru
        bank.at (part + 0x2b + 1) = 4;   // T2 Pickup
        bank.at (part + 0x2b + 2) = 1;   // T3 Flex
        return bank;
    }
}

TEST_CASE ("SetImport reprend les entrees et volumes d'une machine Thru", "[import][machine]")
{
    Folder set;
    auto bank = machinesBank();
    const auto thru = bank.part (1) + 0x33 + 12; // T1, machine Thru
    bank.at (thru + 0) = 2;    // INAB : A
    bank.at (thru + 1) = 127;  // VOL : +12 dB
    bank.at (thru + 3) = 4;    // INCD : C+D
    bank.at (thru + 4) = 32;   // VOL : en dessous de 0 dB
    bank.lock (1, 0, 0, 0) = 3;    // verrou INAB : B
    bank.lock (1, 0, 0, 4) = 64;   // verrou VOL CD : 0 dB
    set.write (bank);

    const auto result = external::importProject (set.project);
    REQUIRE (result.ok());

    const auto& sound = result.project.part (0, 1).track (0);
    CHECK (sound.machine == MachineType::Thru);
    CHECK (sound.param (ParamId::InSource) == static_cast<float> (InputSource::A));
    CHECK (sound.param (ParamId::InGain) == 1.0f);
    CHECK (sound.param (ParamId::InSource2) == static_cast<float> (InputSource::SumCD));
    CHECK (sound.param (ParamId::InGain2) == 0.25f);

    const auto& step = result.project.pattern (0, 1).step (0, 0);
    REQUIRE (step.findLock (ParamId::InSource) != nullptr);
    CHECK (step.findLock (ParamId::InSource)->value == static_cast<float> (InputSource::B));
    REQUIRE (step.findLock (ParamId::InGain2) != nullptr);
    CHECK (step.findLock (ParamId::InGain2)->value == 0.5f);
    CHECK (step.findLock (ParamId::Pitch) == nullptr); // l'octet 0 n'est pas une hauteur
    CHECK (result.report.ignored.count ("p-locks (other settings)") == 0);
}

TEST_CASE ("SetImport garde un Thru neuf a ses reglages par defaut", "[import][machine]")
{
    Folder set;
    set.write (machinesBank());
    const auto result = external::importProject (set.project);
    REQUIRE (result.ok());

    const auto& sound = result.project.part (0, 1).track (0);
    CHECK (sound.param (ParamId::InSource) == static_cast<float> (InputSource::Stereo));
    CHECK (sound.param (ParamId::InGain) == 0.5f);
    CHECK (sound.param (ParamId::InSource2) == static_cast<float> (InputSource::None));
    CHECK (sound.param (ParamId::InGain2) == 0.5f);
}

TEST_CASE ("SetImport reprend le Pickup et signale ce qu'il ne lit pas", "[import][machine]")
{
    Folder set;
    auto bank = machinesBank();
    const auto pickup = bank.part (1) + 0x33 + 30 + 24; // T2, machine Pickup
    bank.at (pickup + 0) = 64 + 5; // PTCH : +1 demi-ton (5 pas par demi-ton)
    bank.at (pickup + 1) = 0;      // DIR
    bank.at (pickup + 4) = 32;     // GAIN (64 = 0 dB)
    const auto setup = bank.part (1) + 0x60b + 12; // RECORDING SETUP de T2
    bank.at (setup + 0) = 0;       // INAB : -
    bank.at (setup + 1) = 3;       // INCD : D
    bank.at (setup + 2) = 31;      // RLEN 32
    bank.at (setup + 3) = 2;       // TRIG : HOLD
    bank.at (setup + 6) = 1;       // FIN
    bank.at (setup + 7) = 2;       // FOUT
    set.write (bank);

    const auto result = external::importProject (set.project);
    REQUIRE (result.ok());

    const auto& sound = result.project.part (0, 1).track (1);
    CHECK (sound.machine == MachineType::Pickup);
    CHECK (sound.param (ParamId::Pitch) == Approx (1.0f));
    CHECK (sound.param (ParamId::LoopDirection) == 1.0f); // ordre supposé : 0 = arrière
    CHECK (sound.param (ParamId::RecSource) == static_cast<float> (InputSource::D));
    CHECK (sound.param (ParamId::RecLength) == 32.0f);
    CHECK (sound.param (ParamId::RecTrig) == 2.0f);
    CHECK (sound.param (ParamId::RecFadeIn) == 1.0f);
    CHECK (sound.param (ParamId::RecFadeOut) == 2.0f);
    CHECK (result.report.ignored.at ("Pickup direction: assumed order, check by ear") == 1);
    CHECK (sound.param (ParamId::LoopFeedback) < 1.0f);
    CHECK (result.report.ignored.at ("Pickup length above x2 and gain curve: approximate") == 1);
}

TEST_CASE ("SetImport reprend RECORDING SETUP des pistes qui enregistrent par trig", "[import][machine]")
{
    Folder set;
    auto bank = machinesBank();
    bank.at (bank.track (1, 2) + 0x29 + 7) |= 1;   // T3 : REC1 (A/B) au pas 1
    const auto setup = bank.part (1) + 0x60b + 24; // T3
    bank.at (setup + 0) = 3;                       // INAB : B
    bank.at (setup + 1) = 2;                       // INCD : C (non lu : le trig est A/B)
    bank.at (setup + 2) = 64;                      // RLEN : MAX
    set.write (bank);

    const auto result = external::importProject (set.project);
    REQUIRE (result.ok());

    const auto& sound = result.project.part (0, 1).track (2);
    CHECK (sound.param (ParamId::RecSource) == static_cast<float> (InputSource::B));
    CHECK (sound.param (ParamId::RecLength) == 0.0f);
    CHECK (sound.param (ParamId::RecTrig) == 0.0f);
    CHECK (result.report.ignored.count ("recorders reading both input pairs: one pair kept") == 0); // le trig ne lit que A/B
}

TEST_CASE ("SetImport reprend la page MIXER du projet", "[import][mixer]")
{
    Folder set ("GAIN_AB=58\r\nGAIN_CD=127\r\nDIR_AB=126\r\nDIR_CD=0\r\nMAIN_LEVEL=127\r\nCUE_LEVEL=0\r\n");
    set.write (machinesBank());
    const auto result = external::importProject (set.project);
    REQUIRE (result.ok());

    const auto& project = result.project;
    CHECK (project.inputGain[0] == Approx (58.0f / 128.0f));
    CHECK (project.inputGain[1] == 1.0f);
    CHECK (project.inputDirect[0] == Approx (126.0f / 127.0f));
    CHECK (project.inputDirect[1] == 0.0f);
    CHECK (project.masterLevelDb == Approx (6.0f));         // +12 dB, moins les 6 dB de réserve
    CHECK (project.cueLevelDb == model::kMixLevelMinDb);
    CHECK (result.report.ignored.count ("mixer page (input volumes, direct monitoring, main and cue levels): approximate curves") == 1);
    CHECK (result.report.ignored.count ("main or cue level above +6 dB: limited to +6 dB") == 0);
}

TEST_CASE ("SetImport laisse le mixeur par defaut quand la page MIXER l'est", "[import][mixer]")
{
    Folder set ("GAIN_AB=64\r\nGAIN_CD=64\r\nDIR_AB=0\r\nDIR_CD=0\r\nMAIN_LEVEL=64\r\nCUE_LEVEL=64\r\n");
    set.write (machinesBank());
    const auto result = external::importProject (set.project);
    REQUIRE (result.ok());

    CHECK (result.project.inputGain[0] == 0.5f);
    CHECK (result.project.inputDirect[0] == 0.0f);
    CHECK (result.project.masterLevelDb == -6.0f); // réserve de niveau
    CHECK (result.project.cueLevelDb == 0.0f);
    CHECK (result.report.ignored.count ("mixer page (input volumes, direct monitoring, main and cue levels): approximate curves") == 0);
}

TEST_CASE ("SetImport reprend la vitesse de chaque piste et la longueur maitresse infinie", "[import][scale]")
{
    Folder set;
    test::SetBankBuilder bank;
    bank.trig (1, 0, 0);
    bank.trig (1, 1, 0);
    bank.trig (1, 2, 0);

    const auto tail = bank.tail (1);
    bank.at (tail + 0) = 0xff;  // longueur maitresse INF
    bank.at (tail + 1) = 0xff;
    bank.at (tail + 2) = 2;     // echelle maitresse x1
    bank.at (tail + 5) = 1;     // mode par piste
    bank.at (tail + 6) = 12;    // chainage : codage inconnu
    bank.at (tail + 7) = 1;     // part 2

    const auto lengthAt = [&] (int t) { return bank.track (1, t) + 0x59; };
    bank.at (lengthAt (0)) = 12;  bank.at (lengthAt (0) + 1) = 2;  // vitesse maitresse : la piste la suit
    bank.at (lengthAt (1)) = 24;  bank.at (lengthAt (1) + 1) = 0;  // x2
    bank.at (lengthAt (2)) = 7;   bank.at (lengthAt (2) + 1) = 6;  // x1/8
    set.write (bank);

    const auto result = external::importProject (set.project);
    REQUIRE (result.ok());

    const auto& pattern = result.project.pattern (0, 1);
    CHECK (pattern.infinite);
    CHECK (pattern.chainAfter == 0);
    CHECK (pattern.length == 24); // la plus longue piste
    CHECK (pattern.trackLength (0) == 12);
    CHECK (pattern.followsScale (0));
    CHECK (pattern.trackScale (1) == model::PatternScale::Two);
    CHECK (pattern.trackScale (2) == model::PatternScale::OneEighth);
    CHECK (result.report.ignored.count ("per-track speed") == 0);
    CHECK (result.report.ignored.at ("pattern chain-after setting (coding unknown): not read") == 1);
}
