#include "AudioFileBuilder.h"
#include "SetProjectBuilder.h"

#include <decatrack/core/Constants.h>
#include <decatrack/core/external/SetImport.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <filesystem>

// Import : Pickup (LEN, GAIN, OP), réglages des recorders (SRC3, LOOP, QREC, QPL, écoute), gain des recorders (lot 1d).
using namespace decatrack;
using Catch::Approx;
using model::ParamId;

namespace
{
    struct Folder
    {
        test::TempDir dir { "set-import-recorder" };
        std::filesystem::path project = dir.path() / "PROJET";

        explicit Folder (const std::string& samples = "")
        {
            std::filesystem::create_directories (project);
            dir.write ("PROJET/project.work", test::setProjectText (false, samples, ""));
        }

        void write (const test::SetBankBuilder& bank) const { dir.write ("PROJET/bank01.work", bank.data()); }
    };

    // Pattern 2 (part 2) : T1 Pickup avec un trig.
    test::SetBankBuilder pickupBank()
    {
        test::SetBankBuilder bank;
        bank.at (bank.tail (1) + 7) = 1;
        bank.trig (1, 0, 0);
        bank.at (bank.part (1) + 0x2b) = 4;
        return bank;
    }
}

TEST_CASE ("SetImport reprend LEN, GAIN et OP du Pickup", "[import]")
{
    Folder set;
    auto bank = pickupBank();
    const auto main = bank.part (1) + 0x33 + 24;
    bank.at (main + 2) = 3;   // LEN : entre x2 et x4
    bank.at (main + 4) = 32;  // GAIN sous 0 dB
    bank.at (main + 5) = 0;   // OP : GAIN seul
    set.write (bank);

    const auto result = external::importProject (set.project);
    REQUIRE (result.ok());
    const auto& pickup = result.project.part (0, 1).track (0);

    CHECK (pickup.param (ParamId::LoopLength) == 2.0f);
    CHECK (pickup.param (ParamId::LoopOp) == 1.0f);
    CHECK (pickup.param (ParamId::LoopFeedback) == Approx (model::inputGainFromUnit (0.25f)));
    CHECK (pickup.param (ParamId::LoopFeedback) < 1.0f);
}

TEST_CASE ("SetImport garde les valeurs d'origine du Pickup", "[import]")
{
    Folder set;
    set.write (pickupBank());

    const auto result = external::importProject (set.project);
    REQUIRE (result.ok());
    const auto& pickup = result.project.part (0, 1).track (0);

    CHECK (pickup.param (ParamId::LoopLength) == 0.0f);
    CHECK (pickup.param (ParamId::LoopOp) == 0.0f);
    CHECK (pickup.param (ParamId::LoopFeedback) == 1.0f);
    CHECK (pickup.param (ParamId::LoopMonitorLevel) == 0.0f); // AB et CD à 0 : pas d'écoute
    CHECK (pickup.param (ParamId::RecQuant) == static_cast<float> (model::LoopQuantize::Off));
    CHECK (pickup.param (ParamId::LoopPlayQuant) == static_cast<float> (model::LoopQuantize::Off));
    CHECK (pickup.param (ParamId::RecLoop) == 1.0f);
    CHECK (pickup.param (ParamId::RecSource2) == 0.0f);
    CHECK (result.report.ignored.count ("Pickup length above x2 and gain curve: approximate") == 0);
}

TEST_CASE ("SetImport reprend SRC3, LOOP, QREC, QPL et l'ecoute des recorders", "[import]")
{
    Folder set;
    auto bank = pickupBank();
    const auto recorder = bank.part (1) + 0x60b;
    bank.at (recorder + 4) = 9;     // SRC3 : MAIN
    bank.at (recorder + 5) = 0;     // LOOP : off
    bank.at (recorder + 8) = 127;   // AB
    bank.at (recorder + 9) = 0;     // QREC : PLEN
    bank.at (recorder + 10) = 4;    // QPL : 4 pas
    set.write (bank);

    const auto result = external::importProject (set.project);
    REQUIRE (result.ok());
    const auto& pickup = result.project.part (0, 1).track (0);

    CHECK (pickup.param (ParamId::RecSource2) == 1.0f);
    CHECK (pickup.param (ParamId::RecLoop) == 0.0f);
    CHECK (pickup.param (ParamId::LoopMonitorLevel) == Approx (1.0f));
    CHECK (pickup.param (ParamId::RecQuant) == static_cast<float> (model::LoopQuantize::Pattern));
    CHECK (pickup.param (ParamId::LoopPlayQuant) == static_cast<float> (model::LoopQuantize::Beat));
    CHECK (result.report.ignored.count ("recorder settings (SRC3, LOOP, quantize, monitor levels): defaults, check the REC pages") == 0);
}

TEST_CASE ("SetImport reprend le gain des enregistreurs", "[import]")
{
    Folder set (test::setSampleBlock ("FLEX", 129, "", "GAIN=48\r\n"));
    set.write (pickupBank());

    const auto result = external::importProject (set.project);
    REQUIRE (result.ok());

    CHECK (result.project.sampleSetup (model::MachineType::Flex, recorderSlot (0)).gainDb == -12.0f); // bloc du projet : 12 dB sous l'origine
    CHECK (result.project.sampleSetup (model::MachineType::Flex, recorderSlot (1)).gainDb == 0.0f);   // +12 dB d'origine : rien à compenser
}
