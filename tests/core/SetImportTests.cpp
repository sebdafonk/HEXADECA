#include "AudioFileBuilder.h"
#include "SetProjectBuilder.h"

#include <decatrack/core/external/MissingSamples.h>
#include <decatrack/core/external/SetImport.h>
#include <decatrack/core/fx/FxKnobs.h>
#include <decatrack/core/model/OctaMode.h>
#include <decatrack/core/model/ProjectSerializer.h>
#include <decatrack/core/session/OctaCompliance.h>
#include <decatrack/core/session/SampleRelink.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using namespace decatrack;
using Catch::Approx;

namespace
{
    // Un Set minimal : PROJET/ à côté de AUDIO/, avec une boucle d'une mesure de 2 s (120 BPM).
    struct SetFolder
    {
        test::TempDir dir { "set-import" };
        std::filesystem::path project = dir.path() / "PROJET";
        std::filesystem::path audio = dir.path() / "AUDIO";

        explicit SetFolder (bool masterTrack)
        {
            std::filesystem::create_directories (project);
            std::filesystem::create_directories (audio);

            test::FileFormat format;
            format.sampleRate = 8000.0;
            dir.write ("AUDIO/loop.wav", test::buildAudioFile (test::makeTestSignal (1, 16000), format));

            const auto samples = test::setSampleBlock ("FLEX", 1, "../AUDIO/loop.wav",
                                                       "TRIM_BARSx100=100\r\nTSMODE=2\r\nLOOPMODE=1\r\nGAIN=48\r\n")
                               + test::setSampleBlock ("FLEX", 2, "../AUDIO/absent.wav", "BPMx24=2880\r\nGAIN=72\r\n")
                               + test::setSampleBlock ("FLEX", 129, "", "")
                               + test::setSampleBlock ("STATIC", 7, "../AUDIO/loop.wav", "");
            dir.write ("PROJET/project.work", test::setProjectText (masterTrack, samples));
        }

        void writeBank (const test::SetBankBuilder& bank) const { dir.write ("PROJET/bank01.work", bank.data()); }
    };

    // Pattern 2 : T1 (Flex, slot 1) avec deux verrous ; piste 8 avec un trig.
    test::SetBankBuilder makeBank (std::size_t tailBytes = 12)
    {
        test::SetBankBuilder bank (tailBytes);

        bank.trig (1, 0, 0);
        bank.trig (1, 0, 60);
        bank.lock (1, 0, 60, 0) = 49;  // -3 demi-tons
        bank.lock (1, 0, 60, 31) = 1;  // slot 2
        bank.lock (1, 0, 60, 17) = 30; // réglage sans équivalent
        bank.trig (1, 7, 4);

        bank.at (bank.tail (1) + 3) = 64; // longueur
        bank.at (bank.tail (1) + 4) = 4;  // x1/2
        bank.at (bank.tail (1) + 7) = 1;  // part 2

        const auto part = bank.part (1);
        bank.at (part + 0x2b) = 1;         // T1 Flex
        bank.at (part + 0x2d3 + 1) = 0;    // slot Flex 1
        bank.at (part + 0x2b + 7) = 0;     // piste 8 Static
        bank.at (part + 0x2d3 + 35) = 6;   // slot Static 7
        bank.at (part + 9) = 24;           // T1 : comp
        bank.at (part + 17) = 8;           // T1 : delay sans envoi
        bank.at (part + 0x19) = 0;         // scène A = 1
        bank.at (part + 0x1a) = 2;         // scène B = 3
        bank.at (part + 1643 + 2 * 256) = 69; // scène 3, T1 : +1 demi-ton
        return bank;
    }
}

TEST_CASE ("SetImport reprend patterns, verrous, parts et samples", "[import]")
{
    SetFolder set (false);
    set.writeBank (makeBank());

    const auto result = external::importProject (set.project);
    REQUIRE (result.ok());

    const auto& project = result.project;
    CHECK (project.name == "PROJET");
    CHECK (project.tempo == Approx (110.0));
    CHECK (project.selection.pattern == 1);

    const auto& pattern = project.pattern (0, 1);
    CHECK (pattern.length == 64);
    CHECK (pattern.scale == model::PatternScale::Half);
    CHECK (pattern.partIndex == 1);
    CHECK (pattern.step (0, 0).trig == model::TrigType::Sample);
    CHECK (pattern.step (7, 4).trig == model::TrigType::Sample);
    CHECK (pattern.step (0, 1).trig == model::TrigType::None);

    const auto& locked = pattern.step (0, 60);
    REQUIRE (locked.findLock (model::ParamId::SampleLock) != nullptr);
    CHECK (locked.findLock (model::ParamId::SampleLock)->value == 2.0f);
    CHECK (locked.findLock (model::ParamId::Pitch)->value == Approx (-3.0f));
    // Boucle et stretch suivent chaque sample (AUTO) : plus de verrous pour les changer.
    CHECK (locked.findLock (model::ParamId::Loop) == nullptr);
    CHECK (locked.findLock (model::ParamId::Stretch) == nullptr);

    const auto& part = project.part (0, 1);
    const auto& t1 = part.track (0);
    CHECK (t1.machine == model::MachineType::Flex);
    CHECK (t1.sampleSlot == 0);
    CHECK (t1.param (model::ParamId::Loop) == 2.0f);    // AUTO
    CHECK (t1.param (model::ParamId::Stretch) == 3.0f); // AUTO
    CHECK (t1.param (model::ParamId::Gate) == 64.0f);
    CHECK (t1.param (model::ParamId::Fx1Type) == 6.0f); // comp
    CHECK (t1.param (model::ParamId::Fx2Type) == 0.0f); // delay inaudible : pas activé
    CHECK (part.track (7).machine == model::MachineType::Static);
    CHECK (part.track (7).sampleSlot == 6);
    CHECK (part.sideScene[0] == 0);
    CHECK (part.sideScene[1] == 2);
    REQUIRE (part.scene (2).find (0, model::ParamId::Pitch) != nullptr);
    CHECK (part.scene (2).find (0, model::ParamId::Pitch)->value == Approx (1.0f));

    CHECK (project.sampleSetup (model::MachineType::Flex, 0).bpm == Approx (120.0f));
    CHECK (project.sampleSetup (model::MachineType::Flex, 0).loopMode == model::LoopMode::On);
    CHECK (project.sampleSetup (model::MachineType::Flex, 0).stretchMode == model::StretchMode::Normal);
    CHECK (project.sampleSetup (model::MachineType::Flex, 0).gainDb == 0.0f);
    CHECK (project.sampleSetup (model::MachineType::Flex, 1).gainDb == 12.0f); // GAIN 72, par demi-dB
    CHECK (project.sampleSetup (model::MachineType::Flex, 1).bpm == Approx (120.0f));
    CHECK (std::filesystem::exists (std::filesystem::path (project.flexSample (0))));
    CHECK (project.staticSample (6) == project.flexSample (0));

    const auto& report = result.report;
    CHECK (report.patterns == 1);
    CHECK (report.trigs == 3);
    CHECK (report.sampleLocks == 1);
    CHECK (report.pitchLocks == 1);
    CHECK (report.samples == 3);
    REQUIRE (report.missingSamples.size() == 1);
    CHECK (report.missingSamples[0] == "../AUDIO/absent.wav");
    CHECK_FALSE (report.text().empty());

    // Le projet converti se sauve et se relit sans perte.
    const auto reloaded = model::loadProject (model::saveProject (project));
    REQUIRE (reloaded.ok());
    CHECK (reloaded.project == project);
}

TEST_CASE ("SetImport dose le delay selon son envoi et son mode repeteur", "[import]")
{
    SetFolder set (false);
    auto bank = makeBank();
    const auto part = bank.part (1);

    // T2, T3, T4 : delay, VOL et SEND à 127 sauf T3 (SEND 64), DIR à 127 ; T4 en répéteur (LOCK).
    for (int t = 1; t <= 3; ++t)
    {
        const auto track = static_cast<std::size_t> (t);
        bank.at (part + 17 + track) = 8;
        bank.at (part + 0x123 + 24 * track + 18 + 2) = 127;
        bank.at (part + 0x123 + 24 * track + 18 + 5) = t == 2 ? 64 : 127;
        bank.at (part + 0x2fb + 30 * track + 18 + 2) = 127;
    }

    bank.at (part + 0x2fb + 30 * 3 + 18 + 4) = 1;
    bank.at (part + 0x2fb + 30 * 3 + 18 + 3) = 1;  // SYNC
    bank.at (part + 0x123 + 24 * 3 + 18) = 63;     // TIME : une noire
    bank.at (part + 1643 + 2 * 256 + 3 * 32 + 29) = 0; // scène 3, T4 : SEND à 0, gelé
    set.writeBank (bank);

    const auto project = external::importProject (set.project).project;
    const auto mix = model::fxKnobParam (1, 5);

    for (int t = 1; t <= 3; ++t)
        CHECK (project.part (0, 1).track (t).param (model::ParamId::Fx2Type)
               == static_cast<float> (fx::FxType::Delay));

    // Le son sec passe entier (dosage <= 0,5) ; en répéteur, aucun écho.
    CHECK (project.part (0, 1).track (1).param (mix) == Approx (0.5f));
    CHECK (project.part (0, 1).track (2).param (mix) == Approx (0.5f)); // SEND ne dose que l'entrée
    CHECK (project.part (0, 1).track (1).param (model::ParamId::DelaySend) == 1.0f);
    CHECK (project.part (0, 1).track (2).param (model::ParamId::DelaySend) == Approx (64.0f / 127.0f));
    CHECK (project.part (0, 1).track (3).param (mix) == 0.0f);

    // Répéteur : temps repris, sans réinjection ; le SEND à 0 d'une scène devient un freeze.
    const auto& repeater = project.part (0, 1).track (3);
    CHECK (std::string (fx::knobs::delayDivisionName (fx::knobs::delayDivision (repeater.param (model::fxKnobParam (1, 0)))))
           == "1/4");
    CHECK (repeater.param (model::fxKnobParam (1, 1)) == 0.0f);
    CHECK (repeater.param (model::ParamId::Freeze) == 0.0f);
    REQUIRE (project.part (0, 1).scene (2).find (3, model::ParamId::Freeze) != nullptr);
    CHECK (project.part (0, 1).scene (2).find (3, model::ParamId::Freeze)->value == 1.0f);
}

TEST_CASE ("SetImport reprend le Lo-Fi, ses verrous de pas et de scene", "[import]")
{
    SetFolder set (false);
    auto bank = makeBank();
    const auto part = bank.part (1);
    bank.at (part + 9) = 28; // T1, FX1 : Lo-Fi

    const std::size_t values = part + 0x123 + 12; // DIST, -, AMF, SRR, BRR, AMD

    for (std::size_t k = 0; k < 6; ++k)
        bank.at (values + k) = 0;

    bank.at (values + 0) = 127;
    bank.at (values + 4) = 127;
    bank.lock (1, 0, 0, 18 + 3) = 127;            // pas 1 : SRR
    bank.at (part + 1643 + 2 * 256 + 18 + 4) = 0; // scène 3 : BRR
    bank.at (part + 1643 + 2 * 256 + 18 + 2) = 6; // scène 3 : AMF, sans équivalent
    set.writeBank (bank);

    const auto result = external::importProject (set.project);
    REQUIRE (result.ok());

    const auto& sound = result.project.part (0, 1).track (0);
    CHECK (sound.param (model::ParamId::Fx1Type) == static_cast<float> (fx::FxType::Lofi));
    CHECK (sound.param (model::fxKnobParam (0, 0)) == 1.0f); // BITS <- BRR
    CHECK (sound.param (model::fxKnobParam (0, 1)) == 0.0f); // SRAT <- SRR
    CHECK (sound.param (model::fxKnobParam (0, 2)) == 1.0f); // DRIV <- DIST
    CHECK (sound.param (model::fxKnobParam (0, 5)) == 1.0f); // MIX

    const auto& step = result.project.pattern (0, 1).step (0, 0);
    REQUIRE (step.findLock (model::fxKnobParam (0, 1)) != nullptr);
    CHECK (step.findLock (model::fxKnobParam (0, 1))->value == 1.0f);

    const auto& scene = result.project.part (0, 1).scene (2);
    REQUIRE (scene.find (0, model::fxKnobParam (0, 0)) != nullptr);
    CHECK (scene.find (0, model::fxKnobParam (0, 0))->value == 0.0f);
    CHECK (result.report.ignored.at ("scene locks (other settings)") == 1);
}

TEST_CASE ("SetImport reprend RATE de la part, des pas et des scenes", "[import]")
{
    SetFolder set (false);
    auto bank = makeBank();
    const auto part = bank.part (1);
    bank.at (part + 0x33 + 6 + 3) = 0;           // T1 Flex : à l'envers
    bank.lock (1, 0, 0, 3) = 127;                // pas 1 : x1
    bank.lock (1, 0, 60, 3) = 0;                 // pas 61 : à l'envers
    bank.at (part + 1643 + 2 * 256 + 3) = 64;    // scène 3, T1 : à l'arrêt
    bank.lock (1, 7, 4, 3) = 0;                  // piste 8 Static : à l'envers
    set.writeBank (bank);

    const auto result = external::importProject (set.project);
    REQUIRE (result.ok());

    CHECK (result.project.part (0, 1).track (0).param (model::ParamId::Rate) == -1.0f);
    CHECK (result.project.part (0, 1).track (1).param (model::ParamId::Rate) == 1.0f);

    const auto& pattern = result.project.pattern (0, 1);
    REQUIRE (pattern.step (0, 0).findLock (model::ParamId::Rate) != nullptr);
    CHECK (pattern.step (0, 0).findLock (model::ParamId::Rate)->value == 1.0f);
    CHECK (pattern.step (0, 60).findLock (model::ParamId::Rate)->value == -1.0f);

    const auto* scene = result.project.part (0, 1).scene (2).find (0, model::ParamId::Rate);
    REQUIRE (scene != nullptr);
    CHECK (scene->value == 0.0f);

    CHECK (result.report.rateLocks == 3);
    // La piste 8, Static, se lit à l'envers comme une piste Flex (module 2e) : plus rien à signaler.
    CHECK (result.report.ignored.count ("reverse playback on a Static machine") == 0);
    CHECK (result.report.ignored.at ("p-locks (other settings)") == 1); // AMP
    CHECK (result.report.ignored.count ("scene locks (other settings)") == 0);
}

TEST_CASE ("SetImport signale les reglages de la piste master sans trigs", "[import]")
{
    for (const bool master : { false, true })
    {
        SetFolder set (master);
        auto bank = makeBank();
        const auto part = bank.part (1);

        // Seul T1 a des trigs ; la piste 8 a un compresseur.
        bank.at (bank.track (1, 7) + 9 + 7) = 0;
        bank.at (part + 17 + 7) = 24;
        set.writeBank (bank);

        const auto result = external::importProject (set.project);
        REQUIRE (result.ok());

        // T1 : un compresseur ; la piste 8 n'en ajoute un que si elle est la piste master.
        CHECK (result.report.ignored.at ("effect settings: approximate, adjust by ear") == (master ? 2 : 1));
        CHECK (result.report.ignored.count ("AMP settings and track levels: approximate, check by ear") == 0);
        CHECK (result.report.ignored.count ("playback settings (start, length, retrig)") == 0);
    }
}

TEST_CASE ("SetImport met la piste master sur la derniere piste", "[import]")
{
    SetFolder set (true);
    set.writeBank (makeBank (8)); // ancien format de pattern

    const auto result = external::importProject (set.project);
    REQUIRE (result.ok());

    const auto& pattern = result.project.pattern (0, 1);
    CHECK (pattern.step (kNumTracks - 1, 4).trig == model::TrigType::Sample);
    CHECK (pattern.step (7, 4).trig == model::TrigType::None);
    CHECK (result.project.part (0, 1).track (kNumTracks - 1).sampleSlot == 6);
    CHECK (result.report.notes.size() == 2); // piste master et réserve de niveau
    CHECK (result.project.masterTrack);
}

TEST_CASE ("SetImport en mode Octatrack garde la piste master sur T8", "[import][octa]")
{
    for (const bool master : { true, false })
    {
        SetFolder set (master);
        set.writeBank (makeBank (8));

        external::ImportOptions options;
        options.octatrack = true;
        const auto result = external::importProject (set.project, options);
        REQUIRE (result.ok());

        const auto& project = result.project;
        CHECK (project.octatrack);
        CHECK (project.masterTrack == master);
        CHECK (project.octaMasterFromLast == master);
        CHECK (project.isMaster (7));
        CHECK (project.pattern (0, 1).step (7, 4).trig == model::TrigType::Sample);
        CHECK (project.pattern (0, 1).step (kNumTracks - 1, 4).trig == model::TrigType::None);
        CHECK (project.part (0, 1).track (7).sampleSlot == 6);

        for (int t = model::kOctaAudioTracks; t < kNumTracks; ++t)
            CHECK (project.part (0, 1).track (t).machine == model::MachineType::Midi);

        CHECK (session::octaViolations (project).empty());

        // Hors du mode, la master du Set revient sur la dernière piste.
        auto normal = project;
        model::setOctaMode (normal, false);
        CHECK (normal.masterTrack == master);
        CHECK (normal.part (0, 1).track (master ? kNumTracks - 1 : 7).sampleSlot == 6);
    }
}

TEST_CASE ("SetImport cherche les samples dans le dossier AUDIO choisi", "[import]")
{
    SetFolder set (false);
    set.writeBank (makeBank());

    // Projet copié hors de son Set.
    const auto copy = set.dir.path() / "copie" / "PROJET";
    std::filesystem::create_directories (copy.parent_path());
    std::filesystem::copy (set.project, copy, std::filesystem::copy_options::recursive);

    CHECK (external::importProject (copy).report.missingSamples.size() == 3);
    CHECK (external::importProject (copy, { set.audio }).report.missingSamples.size() == 1);
    CHECK (external::importProject (copy, { set.dir.path() }).report.missingSamples.size() == 1);
}

TEST_CASE ("SetImport cherche les samples absents dans les dossiers de samples", "[import]")
{
    SetFolder set (false);
    set.writeBank (makeBank());

    // Projet copié hors de son Set : ses deux fichiers présents ne sont plus que dans « banque ».
    const auto copy = set.dir.path() / "copie" / "PROJET";
    const auto library = set.dir.path() / "banque";
    std::filesystem::create_directories (copy.parent_path());
    std::filesystem::copy (set.project, copy, std::filesystem::copy_options::recursive);
    std::filesystem::create_directories (library);
    std::filesystem::copy (set.audio, library / "kits", std::filesystem::copy_options::recursive);

    external::ImportOptions options;
    options.sampleFolders = { set.dir.path() / "nulle part", library };
    const auto result = external::importProject (copy, options);

    REQUIRE (result.ok());
    CHECK (result.report.missingSamples.size() == 1);
    CHECK (std::filesystem::exists (std::filesystem::path (result.project.flexSample (0))));

    // Les réglages qui demandent le fichier sont repris comme depuis le Set.
    const auto reference = external::importProject (set.project).project;

    for (const int slot : { 0, 1 })
        CHECK (result.project.sampleSetup (model::MachineType::Flex, slot)
               == reference.sampleSetup (model::MachineType::Flex, slot));
}

TEST_CASE ("SetImport reprend le tempo par pattern", "[import]")
{
    SetFolder set (false);
    auto bank = makeBank();
    bank.at (bank.tail (1) + 10) = 0x09; // 104 BPM = 2496 / 24
    bank.at (bank.tail (1) + 11) = 0xc0;
    set.writeBank (bank);

    CHECK (external::importProject (set.project).project.tempo == Approx (110.0));

    auto text = test::setProjectText (false, {});
    std::string content (text.begin(), text.end());
    content.insert (content.find ("TEMPOx24"), "PATTERN_TEMPO_ENABLED=1\r\n");
    set.dir.write ("PROJET/project.work", { content.begin(), content.end() });

    const auto project = external::importProject (set.project).project;
    CHECK (project.patternTempo);
    CHECK (project.tempo == Approx (110.0));
    CHECK (project.tempoOf (1) == Approx (104.0));
}

TEST_CASE ("SetImport refuse ce qui n'est pas un projet", "[import]")
{
    test::TempDir dir ("set-import-bad");
    CHECK (external::importProject (dir.path()).error == external::ImportError::NoProject);

    dir.write ("project.work", { 'x', 'y' });
    CHECK (external::importProject (dir.path()).error == external::ImportError::NoProject);

    dir.write ("project.work", test::setProjectText (false, {}));
    CHECK (external::importProject (dir.path()).error == external::ImportError::NoBank);

    auto broken = test::SetBankBuilder().data();
    broken.resize (1000);
    dir.write ("bank01.work", broken);
    CHECK (external::importProject (dir.path()).error == external::ImportError::NoBank);
    CHECK_FALSE (external::SetBank::parse ({}).has_value());
}

TEST_CASE ("SetImport reprend le trim, la boucle et les slices de markers.work", "[import]")
{
    SetFolder set (false);
    set.writeBank (makeBank());

    // markers.work : entrée 0 (Flex, slot 1), fichier de 16000 trames : trim 4000..12000, boucle à 8000, 2 slices.
    std::vector<std::uint8_t> markers (22 + 264 * 784 + 2, 0);
    std::memcpy (markers.data(), "FORM", 4);
    std::memcpy (markers.data() + 8, "DPS1SAMP", 8);
    const auto put = [&] (std::size_t at, std::uint32_t v)
    {
        for (int i = 0; i < 4; ++i)
            markers[at + static_cast<std::size_t> (i)] = static_cast<std::uint8_t> (v >> (24 - 8 * i));
    };
    const std::size_t entry = 22;
    put (entry, 4000);
    put (entry + 4, 12000);
    put (entry + 8, 8000);
    put (entry + 12, 4000);       put (entry + 16, 8000);  put (entry + 20, 0xFFFFFFFFu);
    put (entry + 24, 8000);       put (entry + 28, 12000); put (entry + 32, 10000);
    put (entry + 784 - 4, 2);
    set.dir.write ("PROJET/markers.work", markers);

    const auto result = external::importProject (set.project);
    REQUIRE (result.ok());
    const auto& setup = result.project.sampleSetup (model::MachineType::Flex, 0);
    CHECK (setup.trimStart == Approx (0.25f));
    CHECK (setup.trimEnd == Approx (0.75f));
    CHECK (setup.loopPoint == Approx (0.5f));
    REQUIRE (setup.points.size() == 2);
    CHECK (setup.points[0].start == Approx (0.25f));
    CHECK (setup.points[0].loop < 0.0f);
    CHECK (setup.points[1].loop == Approx (0.625f));
    CHECK (result.report.slicedSamples == 1);
    // Le slot 2 n'a pas de fichier : son trim par défaut ne compte pas comme perdu.
    CHECK (result.report.ignored.count ("trim and slices of missing samples") == 0);
}

TEST_CASE ("SetImport reprend les trigs d'enregistrement et leur entree", "[import]")
{
    SetFolder set (false);
    auto bank = makeBank();
    const auto record = [&] (int t, std::size_t mask, int step) // REC1 : 0x29, REC2 : 0x31, REC3 : 0x39, une fois : 0x41
    {
        bank.at (bank.track (1, t) + mask + 7 - static_cast<std::size_t> (step / 8)) |= static_cast<std::uint8_t> (1u << (step % 8));
    };

    record (0, 0x29, 0);  record (0, 0x41, 0);  // une fois, sur un pas qui joue
    record (0, 0x29, 8);
    record (1, 0x39, 2);                        // SRC3 seul
    record (2, 0x31, 3);  record (2, 0x41, 3);  // C/D, une fois
    set.writeBank (bank);

    const auto result = external::importProject (set.project);
    REQUIRE (result.ok());

    const auto& pattern = result.project.pattern (0, 1);
    CHECK (pattern.step (0, 0).record);
    CHECK (pattern.step (0, 0).recordOneShot);
    CHECK_FALSE (pattern.step (0, 0).oneShot);
    CHECK (pattern.step (0, 8).record);
    CHECK_FALSE (pattern.step (0, 8).recordOneShot);
    CHECK (pattern.step (0, 8).trig == model::TrigType::None);
    CHECK (pattern.step (1, 2).record);
    CHECK (pattern.step (2, 3).record);
    CHECK (pattern.step (2, 3).recordOneShot);
    CHECK (pattern.step (2, 3).condition.isNone());

    const auto& part = result.project.part (0, 1);
    CHECK (part.track (0).param (model::ParamId::RecSource) == 0.0f);
    CHECK (part.track (0).param (model::ParamId::RecSource2) == 0.0f);
    CHECK (part.track (1).param (model::ParamId::RecSource) == static_cast<float> (model::InputSource::None));
    CHECK (part.track (1).param (model::ParamId::RecSource2) == 1.0f);
    CHECK (part.track (2).param (model::ParamId::RecSource) == static_cast<float> (model::InputSource::StereoCD)); // C/D

    CHECK (result.report.recordTrigs == 4);
    CHECK (result.report.oneShotTrigs == 2);
}

TEST_CASE ("SetImport reprend le mode SLICE et la slice de chaque pas", "[import]")
{
    SetFolder set (false);
    auto bank = makeBank();
    const auto part = bank.part (1);
    bank.at (part + 0x1e3 + 6 + 1) = 1;           // T1 Flex : mode SLICE
    bank.at (part + 0x33 + 6 + 1) = 2;            // STRT de la piste : slice 2
    bank.at (part + 0x33 + 6 + 2) = 2;            // LEN (reglage SLIC) : deux slices
    bank.lock (1, 0, 0, 2) = 127;                 // pas 1 : toutes les slices
    bank.at (part + 1643 + 2 * 256 + 2) = 4;      // scene 3 : trois slices
    bank.lock (1, 0, 0, 1) = 6;                   // pas 1 : slice 4
    bank.lock (1, 0, 60, 1) = 4;                  // pas 61 : verrou de sample (slot 2, sans slices)
    bank.at (part + 0x2b + 1) = 2;                // T2 Thru : ne lit aucun sample
    bank.trig (1, 1, 0);
    bank.at (part + 1643 + 2 * 256 + 1) = 4;      // scene 3 : slice 3
    set.writeBank (bank);

    // markers.work : quatre slices de 4000 trames sur le slot Flex 1.
    std::vector<std::uint8_t> markers (22 + 264 * 784 + 2, 0);
    std::memcpy (markers.data(), "FORM", 4);
    std::memcpy (markers.data() + 8, "DPS1SAMP", 8);
    const auto put = [&] (std::size_t at, std::uint32_t v)
    {
        for (int i = 0; i < 4; ++i)
            markers[at + static_cast<std::size_t> (i)] = static_cast<std::uint8_t> (v >> (24 - 8 * i));
    };

    for (std::uint32_t i = 0; i < 4; ++i)
    {
        put (22 + 12 + i * 12, i * 4000);
        put (22 + 12 + i * 12 + 4, (i + 1) * 4000);
        put (22 + 12 + i * 12 + 8, 0xFFFFFFFFu);
    }

    put (22 + 12 + 3 * 12 + 8, 14000);            // la slice 4 seule a un point de boucle
    put (22 + 784 - 4, 4);
    set.dir.write ("PROJET/markers.work", markers);

    const auto result = external::importProject (set.project);
    REQUIRE (result.ok());

    CHECK (result.project.part (0, 1).track (0).param (model::ParamId::Slice) == 2.0f);
    const auto& pattern = result.project.pattern (0, 1);
    REQUIRE (pattern.step (0, 0).findLock (model::ParamId::Slice) != nullptr);
    CHECK (pattern.step (0, 0).findLock (model::ParamId::Slice)->value == 4.0f);
    CHECK (pattern.step (0, 60).findLock (model::ParamId::Slice) == nullptr);

    // Comme sur la machine, seule une slice avec un point de boucle boucle.
    CHECK (result.project.part (0, 1).track (0).param (model::ParamId::Loop) == 0.0f);
    CHECK (pattern.step (0, 0).findLock (model::ParamId::Loop)->value == 2.0f);
    CHECK (pattern.step (0, 60).findLock (model::ParamId::Loop)->value == 2.0f); // autre sample, entier
    CHECK (pattern.step (1, 0).findLock (model::ParamId::Loop) == nullptr);

    const auto* scene = result.project.part (0, 1).scene (2).find (0, model::ParamId::Slice);
    REQUIRE (scene != nullptr);
    CHECK (scene->value == 3.0f);
    CHECK (result.report.sliceLocks == 1);
    CHECK (result.project.part (0, 1).track (0).param (model::ParamId::SliceCount) == 2.0f);
    CHECK (pattern.step (0, 0).findLock (model::ParamId::SliceCount)->value == 64.0f);
    const auto* sceneCount = result.project.part (0, 1).scene (2).find (0, model::ParamId::SliceCount);
    REQUIRE (sceneCount != nullptr);
    CHECK (sceneCount->value == 3.0f);
    CHECK (result.report.ignored.count ("playback settings (start, length, retrig)") == 0);
}

TEST_CASE ("SetImport reprend les verrous de balance et de reverb", "[import]")
{
    SetFolder set (false);
    auto bank = makeBank();
    const auto part = bank.part (1);
    bank.at (part + 9) = 20;              // T1, FX1 : reverb sans envoi dans la part
    bank.lock (1, 0, 0, 16) = 0;          // pas 1 : balance a gauche
    bank.lock (1, 0, 0, 18 + 5) = 127;    // pas 1 : envoi de la reverb
    bank.lock (1, 0, 60, 24 + 1) = 84;    // pas 61 : FB du delay (FX2)
    set.writeBank (bank);

    const auto result = external::importProject (set.project);
    REQUIRE (result.ok());

    const auto& sound = result.project.part (0, 1).track (0);
    CHECK (sound.param (model::ParamId::Fx1Type) == static_cast<float> (fx::FxType::Reverb));
    CHECK (sound.param (model::fxKnobParam (0, 5)) == 0.0f);

    const auto& step = result.project.pattern (0, 1).step (0, 0);
    REQUIRE (step.findLock (model::ParamId::Pan) != nullptr);
    CHECK (step.findLock (model::ParamId::Pan)->value == -1.0f);
    REQUIRE (step.findLock (model::fxKnobParam (0, 5)) != nullptr);
    CHECK (step.findLock (model::fxKnobParam (0, 5))->value == 1.0f);

    CHECK (result.report.balanceLocks == 1);
    CHECK (result.report.reverbLocks == 1);
    CHECK (result.report.ignored.at ("delay p-locks (filter, width or repeater)") == 1); // delay inaudible
}

TEST_CASE ("SetImport reprend le SEND du delay, dans la part, les pas et les scenes", "[import]")
{
    SetFolder set (false);
    auto bank = makeBank();
    const auto part = bank.part (1);
    bank.at (part + 17) = 8;                             // T1, FX2 : delay
    const auto values = part + 0x123 + 18;               // TIME, FB, VOL, BASE, WDTH, SEND
    bank.at (values + 0) = 63;
    bank.at (values + 1) = 0;
    bank.at (values + 2) = 127;
    bank.at (values + 5) = 0;                            // rien n'entre sans verrou
    bank.at (part + 0x2fb + 18 + 2) = 127;               // DIR
    bank.lock (1, 0, 0, 24 + 5) = 127;                   // pas 1 : envoi
    bank.lock (1, 0, 0, 24 + 1) = 127;                   // et reinjection
    bank.lock (1, 0, 60, 24 + 3) = 10;                   // pas 61 : BASE, sans equivalent
    bank.at (part + 1643 + 2 * 256 + 24 + 5) = 64;       // scene 3
    set.writeBank (bank);

    const auto result = external::importProject (set.project);
    REQUIRE (result.ok());

    const auto& sound = result.project.part (0, 1).track (0);
    CHECK (sound.param (model::ParamId::Fx2Type) == static_cast<float> (fx::FxType::Delay));
    CHECK (sound.param (model::ParamId::DelaySend) == 0.0f);
    CHECK (sound.param (model::fxKnobParam (1, 1)) == 0.0f);
    CHECK (sound.param (model::fxKnobParam (1, 5)) == Approx (0.5f));

    const auto& step = result.project.pattern (0, 1).step (0, 0);
    REQUIRE (step.findLock (model::ParamId::DelaySend) != nullptr);
    CHECK (step.findLock (model::ParamId::DelaySend)->value == 1.0f);
    CHECK (step.findLock (model::fxKnobParam (1, 1))->value == 1.0f);

    const auto* scene = result.project.part (0, 1).scene (2).find (0, model::ParamId::DelaySend);
    REQUIRE (scene != nullptr);
    CHECK (scene->value == Approx (64.0f / 127.0f));
    CHECK (result.report.delayLocks == 2);
    CHECK (result.report.ignored.at ("delay p-locks (filter, width or repeater)") == 1);
}

TEST_CASE ("SetImport reprend la page AMP, le volume des pistes et leurs verrous", "[import]")
{
    SetFolder set (false);
    auto bank = makeBank();
    const auto part = bank.part (1);
    const auto amp = part + 0x123 + 6;                   // T1 : ATK, HOLD, REL, VOL, BAL
    bank.at (amp + 1) = 6;
    bank.at (amp + 2) = 13;
    bank.at (amp + 3) = 127;                             // +12 dB : au-dela du Volume d'une note
    bank.at (amp + 4) = 0;
    bank.at (part + 0x1b) = 54;                          // LEVEL moitie : environ -12 dB
    bank.lock (1, 0, 0, 13) = 2;                         // pas 1 : HOLD
    bank.lock (1, 0, 0, 15) = 64;                        // et VOL a 0 dB
    set.writeBank (bank);

    const auto result = external::importProject (set.project);
    REQUIRE (result.ok());

    const auto& sound = result.project.part (0, 1).track (0);
    CHECK (sound.param (model::ParamId::Gate) == 6.0f);
    CHECK (sound.param (model::ParamId::Release) == Approx (104.8f).epsilon (0.01));
    CHECK (sound.param (model::ParamId::Attack) == 0.0f);
    CHECK (sound.param (model::ParamId::Pan) == -1.0f);
    CHECK (sound.param (model::ParamId::Volume) == Approx (1.0f));

    // VOL +12 dB : environ 2 dans le Volume de la note, le reste au mixeur, avec le niveau de piste.
    const float headroom = 1.9382f;
    CHECK (result.project.trackMix (0).levelDb == Approx (-12.04f + 12.0f - headroom).margin (0.01));

    const auto& step = result.project.pattern (0, 1).step (0, 0);
    CHECK (step.findLock (model::ParamId::Gate)->value == 2.0f);
    CHECK (step.findLock (model::ParamId::Volume)->value == Approx (0.8f * 0.314f).epsilon (0.01));
    CHECK (result.report.ampLocks == 2);

    // Une piste aux valeurs d'origine ne change ni son ni mixeur.
    CHECK (result.project.part (0, 1).track (1).param (model::ParamId::Volume) == 0.8f);
    CHECK (result.project.trackMix (1).levelDb == 0.0f);
}

TEST_CASE ("SetImport reprend les conditions et le micro-timing", "[import]")
{
    SetFolder set (false);
    auto bank = makeBank();
    const auto settings = bank.track (1, 0) + 0x8a2;
    const auto put = [&] (int step, std::uint8_t high, std::uint8_t low)
    {
        bank.trig (1, 0, step);
        bank.at (settings + 2 * static_cast<std::size_t> (step)) = high;
        bank.at (settings + 2 * static_cast<std::size_t> (step) + 1) = low;
    };

    put (1, 0, 1);       // FILL
    put (2, 0, 19);      // 50 %
    put (3, 0, 31);      // 2:2
    put (4, 0, 64);      // 8:8
    put (5, 1, 0);       // +2/24 de pas
    put (6, 31, 0x88);   // -1/24, et !1ST
    put (7, 32, 0);      // TRIG COUNT 2
    set.writeBank (bank);

    const auto result = external::importProject (set.project);
    REQUIRE (result.ok());

    const auto& pattern = result.project.pattern (0, 1);
    const auto condition = [&] (int step) { return pattern.step (0, step).condition; };
    CHECK (condition (1) == model::makeCondition (static_cast<int> (model::ConditionType::Fill)));
    CHECK (condition (2) == model::makeCondition (static_cast<int> (model::ConditionType::Probability), 50));
    CHECK (condition (3) == model::makeCondition (static_cast<int> (model::ConditionType::Ratio), 2, 2));
    CHECK (condition (4) == model::makeCondition (static_cast<int> (model::ConditionType::Ratio), 8, 8));
    CHECK (condition (6).type == model::ConditionType::NotFirst);
    CHECK (pattern.step (0, 5).microTiming == 2);
    CHECK (pattern.step (0, 6).microTiming == -1);
    CHECK (pattern.step (0, 7).microTiming == 0);
    CHECK (result.report.conditions == 5);
    CHECK (result.report.microTimings == 2);
    REQUIRE (pattern.step (0, 7).findLock (model::ParamId::TrigCount) != nullptr);
    CHECK (pattern.step (0, 7).findLock (model::ParamId::TrigCount)->value == 2.0f);
    CHECK (pattern.step (0, 1).findLock (model::ParamId::TrigCount) == nullptr);
    CHECK (result.report.trigCounts == 1);
}

TEST_CASE ("SetImport ne lit pas les conditions des anciens fichiers", "[import]")
{
    SetFolder set (false);
    auto bank = makeBank (8);
    bank.at (21) = 21;
    const auto block = bank.track (1, 0);
    bank.at (block + 0x8e2) = 1; // valeur d'origine de l'ancien format
    set.writeBank (bank);

    const auto result = external::importProject (set.project);
    REQUIRE (result.ok());
    CHECK (result.report.conditions == 0);
    CHECK (result.report.ignored.count ("trig conditions or micro-timing of an old file format") == 0);
}

TEST_CASE ("SetImport reprend le swing qui decale le plus de trigs", "[import]")
{
    SetFolder folder (false);
    test::SetBankBuilder bank;
    // T1 : pas 2 et 4, swing 66 % ; T2 : pas 2, 54 % ; T3 : pas 1 seul, 70 % (sans effet).
    for (const int step : { 1, 3 })
        bank.trig (0, 0, step);
    bank.trig (0, 1, 1);
    bank.trig (0, 2, 0);
    bank.at (bank.track (0, 0) + 0x5b) = 16;
    bank.at (bank.track (0, 1) + 0x5b) = 4;
    bank.at (bank.track (0, 2) + 0x5b) = 20;

    for (int t = 0; t < 3; ++t)
        for (int i = 0; i < 8; ++i)
            bank.at (bank.track (0, t) + 0x49 + static_cast<std::size_t> (i)) = 0xaa;

    folder.writeBank (bank);
    const auto result = external::importProject (folder.project);

    REQUIRE (result.ok());
    const auto& pattern = result.project.pattern (0, 0);
    CHECK (pattern.swing == 66);
    CHECK (pattern.tracks[0].swing == model::kFollowPatternSwing);
    CHECK (pattern.trackSwing (1) == 54); // son propre dosage
    CHECK (pattern.trackSwing (2) == 70);
}

TEST_CASE ("SetImport reprend le filtre BASE WIDTH, ses verrous et ses scenes", "[import]")
{
    using P = model::ParamId;
    SetFolder folder (false);
    test::SetBankBuilder bank;
    bank.trig (0, 0, 0);
    const auto part = bank.part (0);
    bank.at (part + 0x2b) = 1;
    bank.at (part + 9) = 4; // FX1 : filtre
    const auto values = part + 0x123 + 12;
    bank.at (values) = 40;      // BASE
    bank.at (values + 1) = 60;  // WIDTH
    bank.at (values + 2) = 64;  // Q
    bank.at (values + 3) = 64;  // DEPTH nul
    bank.lock (0, 0, 0, 19) = 20;          // verrou de WIDTH
    bank.at (part + 1643 + 18) = 80;       // scene 1 : BASE
    folder.writeBank (bank);
    const auto result = external::importProject (folder.project);

    REQUIRE (result.ok());
    const auto& sound = result.project.part (0, 0).track (0);
    CHECK (sound.param (P::FilterType) == 3.0f); // passe-haut
    CHECK (sound.param (P::FilterFreq) > 170.0f);
    CHECK (sound.param (P::FilterFreq) < 180.0f);
    CHECK (sound.param (P::FilterHighCut) > sound.param (P::FilterFreq));
    CHECK (sound.param (P::FilterHighCut) < 20000.0f);
    CHECK (sound.param (P::FilterReso) == Approx (64.0f / 127.0f));

    const auto& step = result.project.pattern (0, 0).step (0, 0);
    REQUIRE (step.findLock (P::FilterHighCut) != nullptr);
    CHECK (step.findLock (P::FilterHighCut)->value < sound.param (P::FilterHighCut));
    CHECK (step.findLock (P::FilterFreq) != nullptr);
}

TEST_CASE ("SetImport reprend la reverb en envoi et le verrou de son entree", "[import]")
{
    using P = model::ParamId;
    SetFolder folder (false);
    test::SetBankBuilder bank;
    bank.trig (0, 0, 0);
    const auto part = bank.part (0);
    bank.at (part + 0x2b) = 1;
    bank.at (part + 17) = 22; // FX2 : reverb sombre
    const auto values = part + 0x123 + 18;
    bank.at (values) = 90;      // TIME
    bank.at (values + 4) = 127; // LP ouvert
    bank.at (values + 5) = 40;  // MIX
    bank.at (part + 0x2fb + 18 + 5) = 1; // MIXF : SEND
    bank.lock (0, 0, 0, 24 + 5) = 127;
    folder.writeBank (bank);
    const auto result = external::importProject (folder.project);

    REQUIRE (result.ok());
    const auto& sound = result.project.part (0, 0).track (0);
    CHECK (sound.param (P::Fx2Type) == 2.0f);
    CHECK (sound.param (P::Fx2A) == Approx (90.0f / 127.0f));
    CHECK (sound.param (P::Fx2F) == 0.5f);
    CHECK (sound.param (P::ReverbSend) == Approx (40.0f / 127.0f));

    const auto& step = result.project.pattern (0, 0).step (0, 0);
    REQUIRE (step.findLock (P::ReverbSend) != nullptr);
    CHECK (step.findLock (P::ReverbSend)->value == 1.0f);
    CHECK (step.findLock (P::Fx2F) == nullptr);
}

TEST_CASE ("SetImport reprend les LFO et leurs verrous de profondeur", "[import]")
{
    using P = model::ParamId;
    SetFolder folder (false);
    test::SetBankBuilder bank;
    bank.trig (0, 0, 0);
    const auto part = bank.part (0);
    bank.at (part + 0x2b) = 1;
    const auto main = part + 0x123;
    const auto setup = part + 0x2fb;
    bank.at (main) = 127;     // SPD1
    bank.at (main + 3) = 64;  // DEP1
    bank.at (setup) = 16;     // PMTR1 : balance
    bank.at (setup + 3) = 3;  // WAVE1 : dent de scie
    bank.at (setup + 24) = 2; // MULT1
    bank.at (setup + 27) = 3; // TRIG1 : ONE
    bank.at (setup + 1) = 4;  // PMTR2 : retrig, sans equivalent
    bank.at (main + 4) = 10;  // DEP2
    bank.lock (0, 0, 0, 9) = 32; // verrou de DEP1
    folder.writeBank (bank);
    const auto result = external::importProject (folder.project);

    REQUIRE (result.ok());
    const auto& sound = result.project.part (0, 0).track (0);
    CHECK (sound.param (P::Lfo1Dest) == 3.0f); // Pan
    CHECK (sound.param (P::Lfo1Depth) == 1.0f);
    CHECK (sound.param (P::Lfo1Speed) == 63.0f);
    CHECK (sound.param (P::Lfo1Mult) == 3.0f);
    CHECK (sound.param (P::Lfo1Wave) == 3.0f);
    CHECK (sound.param (P::Lfo1Trig) == 3.0f);
    CHECK (sound.param (P::Lfo2Depth) == 0.0f);

    const auto& step = result.project.pattern (0, 0).step (0, 0);
    REQUIRE (step.findLock (P::Lfo1Depth) != nullptr);
    CHECK (step.findLock (P::Lfo1Depth)->value == Approx (0.5f));
}

TEST_CASE ("SetImport reprend le retrig et les trigs de slide", "[import]")
{
    using P = model::ParamId;
    SetFolder folder (false);
    test::SetBankBuilder bank;
    bank.trig (0, 0, 0);
    bank.trig (0, 0, 8);
    bank.at (bank.track (0, 0) + 0x51 + 7) = 1; // slide au pas 1
    const auto part = bank.part (0);
    bank.at (part + 0x2b) = 1;
    bank.at (part + 0x33 + 6 + 4) = 2;  // RTRG
    bank.at (part + 0x33 + 6 + 5) = 39; // RTIM : un demi-pas
    bank.lock (0, 0, 8, 4) = 5;
    bank.lock (0, 0, 8, 5) = 79;
    folder.writeBank (bank);
    const auto result = external::importProject (folder.project);

    REQUIRE (result.ok());
    const auto& sound = result.project.part (0, 0).track (0);
    CHECK (sound.param (P::RetrigCount) == 2.0f);
    CHECK (sound.param (P::RetrigTime) == 0.5f);

    const auto& pattern = result.project.pattern (0, 0);
    CHECK (pattern.step (0, 0).slide);
    CHECK_FALSE (pattern.step (0, 8).slide);
    REQUIRE (pattern.step (0, 8).findLock (P::RetrigCount) != nullptr);
    CHECK (pattern.step (0, 8).findLock (P::RetrigCount)->value == 5.0f);
    CHECK (pattern.step (0, 8).findLock (P::RetrigTime)->value == 1.0f);
}

TEST_CASE ("SetImport rend compte de son avancement et peut etre abandonne", "[import]")
{
    SetFolder set (false);
    set.writeBank (makeBank());

    std::vector<external::ImportProgress> steps;
    external::ImportOptions options;
    options.progress = [&steps] (const external::ImportProgress& p)
    {
        steps.push_back (p);
        return true;
    };

    REQUIRE (external::importProject (set.project, options).ok());
    REQUIRE_FALSE (steps.empty());
    CHECK (steps.front().stage == external::ImportStage::Project);
    CHECK (steps.front().fraction == 0.0f);
    CHECK (steps.back().stage == external::ImportStage::Convert);
    CHECK (steps.back().fraction == Approx (1.0f));

    for (std::size_t i = 1; i < steps.size(); ++i)
    {
        CHECK (steps[i].stage >= steps[i - 1].stage);
        CHECK (steps[i].fraction >= steps[i - 1].fraction);
    }

    // Abandon à chaque appel possible : plus aucun appel ensuite.
    for (int stopAt = 0; stopAt < static_cast<int> (steps.size()); ++stopAt)
    {
        int calls = 0;
        options.progress = [&calls, stopAt] (const external::ImportProgress&) { return calls++ < stopAt; };
        CHECK (external::importProject (set.project, options).error == external::ImportError::Cancelled);
        CHECK (calls == stopAt + 1);
    }
}

TEST_CASE ("findByName signale les fichiers examines et s'arrete sur demande", "[import]")
{
    test::TempDir dir ("find-progress");

    for (int i = 0; i < 200; ++i)
        dir.write ("f" + std::to_string (i) + ".wav", { 'x' });

    std::vector<std::size_t> scanned;
    const std::vector<std::filesystem::path> wanted { "absent.wav" };

    session::findByName (wanted, dir.path(), [&scanned] (std::size_t n)
    {
        scanned.push_back (n);
        return true;
    });
    CHECK (scanned == std::vector<std::size_t> { 64, 128, 192 });

    scanned.clear();
    session::findByName (wanted, dir.path(), [&scanned] (std::size_t n)
    {
        scanned.push_back (n);
        return false;
    });
    CHECK (scanned == std::vector<std::size_t> { 64 });
}

TEST_CASE ("Each import appends its missing samples to the log")
{
    test::TempDir folder ("missing-log");
    const auto log = folder.path() / "sub" / "Missing samples.txt";
    external::ImportReport report;
    report.missingSamples = { "../AUDIO/kick.wav", "../AUDIO/kick.wav", "../AUDIO/snare.wav" };

    REQUIRE (external::appendMissingSamples (log, report, "SetA", "first"));
    REQUIRE (external::appendMissingSamples (log, external::ImportReport {}, "SetB", "second"));

    std::ifstream in (log);
    const std::string text { std::istreambuf_iterator<char> (in), std::istreambuf_iterator<char>() };
    CHECK (text == "=== first - SetA ===\nMissing samples: 2\n  ../AUDIO/kick.wav\n  ../AUDIO/snare.wav\n\n"
                   "=== second - SetB ===\nMissing samples: none\n\n");
}

TEST_CASE ("SetImport garde ou les samples ont ete trouves et ne les cherche plus", "[import]")
{
    SetFolder set (false);
    set.writeBank (makeBank());

    // Un sample absent du Set, rangé dans un dossier de l'utilisateur : trouvé en le cherchant.
    test::TempDir library ("set-import-library");
    std::filesystem::create_directories (library.path() / "deep");
    const auto absent = library.write ("deep/absent.wav", test::buildAudioFile (test::makeTestSignal (1, 4000), {}));

    external::ImportOptions options;
    options.sampleFolders.push_back (library.path());
    const auto first = external::importProject (set.project, options);
    REQUIRE (first.ok());
    CHECK (first.report.missingSamples.empty());
    REQUIRE (first.locatedSamples.size() == 3);

    bool kept = false;

    for (const auto& [stored, file] : first.locatedSamples)
        kept = kept || (stored == "../AUDIO/absent.wav" && std::filesystem::equivalent (file, absent));

    CHECK (kept);

    // Deuxième import sans aucun dossier de recherche : l'emplacement mémorisé suffit.
    external::ImportOptions again;
    again.knownSamples = first.locatedSamples;
    const auto second = external::importProject (set.project, again);
    REQUIRE (second.ok());
    CHECK (second.report.missingSamples.empty());
    CHECK (second.project.flexSample (1) == first.project.flexSample (1));

    // Sans la mémoire, le sample reste introuvable.
    const auto lost = external::importProject (set.project);
    CHECK (lost.report.missingSamples.size() == 1);
}
