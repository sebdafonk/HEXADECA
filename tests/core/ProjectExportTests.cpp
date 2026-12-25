#include "AudioFileBuilder.h"

#include <decatrack/core/model/ProjectFile.h>
#include <decatrack/core/session/PatternEditing.h>
#include <decatrack/core/session/ProjectExport.h>

#include <catch2/catch_test_macros.hpp>

#include <filesystem>

using namespace decatrack;

namespace
{
    std::vector<std::uint8_t> wav (int seed) { return test::buildAudioFile (test::makeTestSignal (1, 800 + seed), {}); }
}

TEST_CASE ("ProjectExport copie les samples utilises et releve les chemins", "[export]")
{
    test::TempDir source ("export-source");
    test::TempDir target ("export-target");
    std::filesystem::create_directories (source.path() / "a");
    std::filesystem::create_directories (source.path() / "b");

    // Deux fichiers de même nom dans des dossiers différents, un partagé par deux slots, un absent.
    const auto kickA = source.write ("a/kick.wav", wav (1));
    const auto kickB = source.write ("b/kick.wav", wav (2));

    model::Project project;
    project.name = "My: project";
    project.setFlexSample (0, session::utf8FromPath (kickA));
    project.setFlexSample (1, session::utf8FromPath (kickB));
    project.setStaticSample (3, session::utf8FromPath (kickA));
    project.setFlexSample (2, session::utf8FromPath (source.path() / "absent.wav"));

    model::SampleSetup setup;
    setup.gainDb = 6.0f;
    project.setSampleSetup (model::MachineType::Flex, 1, setup);

    const auto result = session::exportProject (project, target.path());
    REQUIRE (result.ok);
    CHECK (result.copied == 2);
    REQUIRE (result.missing.size() == 1);
    CHECK (result.failed.empty());
    CHECK (result.folder.filename() == "My project");
    CHECK (std::filesystem::exists (result.folder / "Samples" / "kick.wav"));
    CHECK (std::filesystem::exists (result.folder / "Samples" / "kick (2).wav"));
    CHECK (std::filesystem::exists (result.projectFile));

    // Le projet exporté se relit depuis son dossier, sans les sources.
    const auto bytes = model::readProjectBytes (result.projectFile);
    REQUIRE (bytes);
    const auto loaded = model::decodeProject (*bytes, result.folder);
    REQUIRE (loaded.ok());
    const auto& exported = loaded.project;
    CHECK (std::filesystem::path (session::pathFromUtf8 (exported.flexSample (0))).parent_path()
           == result.folder / "Samples");
    CHECK (exported.flexSample (1) != exported.flexSample (0));
    CHECK (exported.staticSample (3) == exported.flexSample (0)); // un seul fichier copié
    CHECK (exported.flexSample (2) == project.flexSample (2));    // absent : chemin d'origine
    CHECK (exported.sampleSetup (model::MachineType::Flex, 1).gainDb == 6.0f);

    // Un second export au même endroit n'écrase pas le premier.
    const auto second = session::exportProject (project, target.path());
    REQUIRE (second.ok);
    CHECK (second.folder != result.folder);
}

TEST_CASE ("ProjectExport peut etre abandonne", "[export]")
{
    test::TempDir source ("export-cancel-source");
    test::TempDir target ("export-cancel-target");
    model::Project project;
    project.setFlexSample (0, session::utf8FromPath (source.write ("x.wav", wav (1))));

    const auto result = session::exportProject (project, target.path(), [] (const session::ExportProgress&) { return false; });
    CHECK (result.cancelled);
    CHECK_FALSE (result.ok);
}

TEST_CASE ("ProjectExport nettoie le nom du fichier", "[export]")
{
    CHECK (session::exportFileName ("a/b:c*") == "abc");
    CHECK (session::exportFileName ("  ") == "Project");
    CHECK (session::exportFileName ("") == "Project");
    CHECK (session::exportFileName ("Set 1.") == "Set 1");
}
