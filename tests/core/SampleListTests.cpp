#include <decatrack/core/sample/SampleManager.h>
#include "AudioFileBuilder.h"
#include <catch2/catch_test_macros.hpp>

#include <decatrack/core/model/ProjectSerializer.h>
#include <decatrack/core/sample/SampleOverview.h>
#include <decatrack/core/serial/ByteStream.h>

#include <string>

using namespace decatrack;

TEST_CASE ("Sample list round trips through the project format", "[core][model][samples]")
{
    model::Project project;
    project.setFlexSample (0, "C:/kit/kick.wav");
    project.setFlexSample (kNumFlexSlots - 1, "D:/Samples/\xc3\xa9t\xc3\xa9.aiff");
    project.setStaticSample (5, "E:/long/loop.wav");
    project.setFlexSample (kNumFlexSlots, "ignored.wav"); // slot invalide : ignoré

    const auto bytes = model::saveProject (project);
    const auto loaded = model::loadProject (bytes);

    REQUIRE (loaded.ok());
    CHECK (loaded.project == project);
    CHECK (loaded.project.flexSample (kNumFlexSlots - 1) == "D:/Samples/\xc3\xa9t\xc3\xa9.aiff");
    CHECK (loaded.project.staticSample (5) == "E:/long/loop.wav");
    CHECK (loaded.project.flexSample (1).empty());
}

TEST_CASE ("Empty sample list costs nothing in the file", "[core][model][samples]")
{
    const model::Project empty;
    model::Project withSample;
    withSample.setFlexSample (3, "a.wav");

    CHECK (model::saveProject (empty).size() < model::saveProject (withSample).size());
    CHECK (withSample.samples.isDefault() == false);

    withSample.setFlexSample (3, {});
    CHECK (model::saveProject (empty) == model::saveProject (withSample));
}

TEST_CASE ("Unknown sample lists are skipped when loading", "[core][model][samples]")
{
    // Fichier fabriqué : un chunk SMPL pour une liste 7 (future), puis un slot Flex valide.
    std::vector<std::uint8_t> bytes;
    serial::ByteWriter w (bytes);
    w.u32 (serial::makeTag ('D', 'T', 'P', 'J'));
    w.u32 (model::kProjectFormatVersion);

    for (const std::uint8_t list : { std::uint8_t { 7 }, std::uint8_t { 0 } })
    {
        const auto marker = w.beginChunk (serial::makeTag ('S', 'M', 'P', 'L'));
        w.u8 (list);
        w.u16 (2);
        w.string ("x.wav");
        w.endChunk (marker);
    }

    const auto loaded = model::loadProject (bytes);
    REQUIRE (loaded.ok());
    CHECK (loaded.project.flexSample (2) == "x.wav");
    CHECK (loaded.project.staticSample (2).empty());
}

TEST_CASE ("Sample overview keeps the peak of each column", "[core][sample][overview]")
{
    render::MultiChannelBuffer audio (2, 1000);
    audio.channel (0)[10] = -0.5f;   // colonne 0 (10 colonnes de 100 trames)
    audio.channel (1)[150] = 0.25f;  // colonne 1, canal droit
    audio.channel (0)[999] = 3.0f;   // dernière colonne, bornée à 1

    const auto peaks = sample::computeOverview (audio, 10);
    REQUIRE (peaks.size() == 10);
    CHECK (peaks[0] == 0.5f);
    CHECK (peaks[1] == 0.25f);
    CHECK (peaks[2] == 0.0f);
    CHECK (peaks[9] == 1.0f);

    // Plus de colonnes que de trames : chaque colonne voit au moins une trame.
    render::MultiChannelBuffer tiny (1, 3);
    tiny.channel (0)[1] = 0.75f;
    const auto stretched = sample::computeOverview (tiny, 9);
    REQUIRE (stretched.size() == 9);
    CHECK (stretched[4] == 0.75f);

    CHECK (sample::computeOverview (render::MultiChannelBuffer {}, 10).empty());
    CHECK (sample::computeOverview (audio, 0).empty());
}

TEST_CASE ("Sample overview of a file matches the one in memory", "[core][sample][overview]")
{
    test::TempDir dir ("file-overview");
    const auto audio = test::makeTestSignal (2, 200000);
    test::FileFormat format;
    format.isFloat = true;
    format.bitsPerSample = 32;
    const auto file = dir.write ("long.wav", test::buildAudioFile (audio, format));

    CHECK (sample::computeFileOverview (file) == sample::computeOverview (audio));
    CHECK (sample::computeFileOverview (file, 3) == sample::computeOverview (audio, 3)); // tranches > un morceau
    CHECK (sample::computeFileOverview (dir.path() / "absent.wav").empty());

    sample::SampleManagerConfig config;
    config.startThreads = false;
    sample::SampleManager manager (config);
    manager.loadStatic (0, file);
    manager.waitUntilIdle();
    CHECK (manager.status (sample::SlotKind::Static, 0).overview == sample::computeOverview (audio));
}
