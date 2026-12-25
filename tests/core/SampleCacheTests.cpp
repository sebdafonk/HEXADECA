#include <catch2/catch_test_macros.hpp>

#include "AudioFileBuilder.h"

#include <decatrack/core/sample/SampleCache.h>

#include <atomic>
#include <chrono>
#include <thread>

using namespace decatrack;
using namespace decatrack::sample;
using decatrack::test::Container;

namespace
{
    std::filesystem::path writeTestWav (const test::TempDir& dir, const std::string& name, int numChannels, std::int64_t numFrames)
    {
        return dir.write (name, test::buildAudioFile (test::makeTestSignal (numChannels, numFrames),
                                                      { Container::Wav, 16, false, "", 44100.0 }));
    }
}

TEST_CASE ("Cache loads a file once and shares it", "[core][sample][cache]")
{
    const test::TempDir dir ("cache_dedup");
    const auto file = writeTestWav (dir, "kick.wav", 2, 1000);
    SampleCache cache;

    auto first = cache.load (file);
    REQUIRE (first.sample != nullptr);
    CHECK_FALSE (first.fromCache);

    // Même fichier par un autre chemin (relatif à « . », casse différente sous Windows).
    auto otherSpelling = file.parent_path() / "." / file.filename();
   #if defined (_WIN32)
    otherSpelling = file.parent_path() / "." / "KICK.WAV";
   #endif
    auto second = cache.load (otherSpelling);

    CHECK (second.sample == first.sample);
    CHECK (second.fromCache);
    CHECK (cache.numDecodes() == 1);
    CHECK (cache.numLoaded() == 1);
    CHECK (cache.bytesInUse() == 2 * 1000 * sizeof (float));
}

TEST_CASE ("Cache releases a sample when its last holder lets go", "[core][sample][cache]")
{
    const test::TempDir dir ("cache_release");
    const auto file = writeTestWav (dir, "snare.wav", 1, 500);
    SampleCache cache;

    auto a = cache.load (file).sample;
    auto b = cache.load (file).sample;
    REQUIRE (a != nullptr);
    REQUIRE (a == b);

    a.reset();
    CHECK (cache.numLoaded() == 1); // b le tient encore
    CHECK (cache.bytesInUse() == 500 * sizeof (float));

    b.reset();
    CHECK (cache.numLoaded() == 0);
    CHECK (cache.bytesInUse() == 0);

    // Rechargé : nouveau décodage.
    auto c = cache.load (file).sample;
    REQUIRE (c != nullptr);
    CHECK (cache.numDecodes() == 2);
}

TEST_CASE ("Cache reloads a file modified on disk", "[core][sample][cache]")
{
    const test::TempDir dir ("cache_modified");
    const auto file = writeTestWav (dir, "loop.wav", 1, 100);
    SampleCache cache;

    auto before = cache.load (file).sample;
    REQUIRE (before != nullptr);

    writeTestWav (dir, "loop.wav", 1, 200); // taille différente
    auto after = cache.load (file).sample;

    REQUIRE (after != nullptr);
    CHECK (after != before);
    CHECK (after->numFrames() == 200);
    CHECK (before->numFrames() == 100); // l'ancienne version reste valide pour ses détenteurs
}

TEST_CASE ("Cache refuses a load over the ram budget", "[core][sample][cache]")
{
    const test::TempDir dir ("cache_budget");
    const auto small = writeTestWav (dir, "small.wav", 1, 1000);
    const auto big = writeTestWav (dir, "big.wav", 2, 4000);
    SampleCache cache (10000); // octets

    auto kept = cache.load (small);
    REQUIRE (kept.sample != nullptr); // 4000 octets

    const auto refused = cache.load (big); // 32000 octets
    CHECK (refused.sample == nullptr);
    CHECK_FALSE (refused.error.empty());
    CHECK (cache.bytesInUse() == 4000);

    cache.setBudgetBytes (100000);
    CHECK (cache.budgetBytes() == 100000);
    CHECK (cache.load (big).sample != nullptr);
}

TEST_CASE ("Cache reports missing and invalid files", "[core][sample][cache]")
{
    const test::TempDir dir ("cache_errors");
    SampleCache cache;

    const auto missing = cache.load (dir.path() / "nothing.wav");
    CHECK (missing.sample == nullptr);
    CHECK_FALSE (missing.error.empty());

    const auto junk = cache.load (dir.write ("junk.wav", std::vector<std::uint8_t> (200, 7)));
    CHECK (junk.sample == nullptr);
    CHECK_FALSE (junk.error.empty());
    CHECK (cache.bytesInUse() == 0);
    CHECK (cache.numLoaded() == 0);
}

TEST_CASE ("Concurrent loads of the same file decode once", "[core][sample][cache]")
{
    const test::TempDir dir ("cache_concurrent");
    const auto file = writeTestWav (dir, "pad.wav", 2, 20000);
    SampleCache cache;

    // Le premier décodage attend que le second chargement soit lancé.
    std::atomic<bool> decoding { false };
    std::atomic<bool> release { false };
    cache.setDecodeHook ([&] (const std::filesystem::path&)
    {
        decoding = true;

        while (! release)
            std::this_thread::yield();
    });

    std::shared_ptr<const SampleData> fromThread;
    std::thread loader ([&] { fromThread = cache.load (file).sample; });

    while (! decoding)
        std::this_thread::yield();

    std::shared_ptr<const SampleData> fromMain;
    std::thread second ([&] { fromMain = cache.load (file).sample; });

    std::this_thread::sleep_for (std::chrono::milliseconds (20));
    release = true;
    loader.join();
    second.join();

    REQUIRE (fromThread != nullptr);
    CHECK (fromMain == fromThread);
    CHECK (cache.numDecodes() == 1);
}

TEST_CASE ("Shared cache is common to all users of the process", "[core][sample][cache]")
{
    auto a = SampleCache::shared();
    auto b = SampleCache::shared();
    CHECK (a == b);
    CHECK (a->budgetBytes() == kDefaultFlexBudgetBytes);
}
