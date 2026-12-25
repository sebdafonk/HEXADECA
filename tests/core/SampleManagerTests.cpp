#include <catch2/catch_test_macros.hpp>

#include "AllocationTracker.h"
#include "AudioFileBuilder.h"

#include <decatrack/core/sample/SampleManager.h>

#include <atomic>
#include <chrono>
#include <thread>

using namespace decatrack;
using namespace decatrack::sample;
using decatrack::test::Container;

namespace
{
    std::filesystem::path writeTestFile (const test::TempDir& dir, const std::string& name, int numChannels, std::int64_t numFrames)
    {
        return dir.write (name, test::buildAudioFile (test::makeTestSignal (numChannels, numFrames),
                                                      { Container::Wav, 24, false, "", 48000.0 }));
    }

    SampleManagerConfig manualConfig (std::shared_ptr<SampleCache> cache)
    {
        SampleManagerConfig config;
        config.cache = std::move (cache);
        config.startThreads = false;
        return config;
    }
}

TEST_CASE ("Manager loads flex and static slots off the audio thread", "[core][sample][manager]")
{
    const test::TempDir dir ("manager_load");
    const auto file = writeTestFile (dir, "hat.wav", 2, 2000);
    SampleManager manager (manualConfig (std::make_shared<SampleCache>()));

    REQUIRE (manager.acquireSlots() != nullptr); // tableau vide publié dès la construction
    REQUIRE (manager.loadFlex (3, file));
    REQUIRE (manager.loadStatic (kNumStaticSlots - 1, file));
    CHECK_FALSE (manager.loadFlex (kNumFlexSlots, file));
    CHECK_FALSE (manager.loadStatic (-1, file));

    CHECK (manager.status (SlotKind::Flex, 3).state == SlotState::Loading);
    CHECK (manager.acquireSlots()->flexSample (3) == nullptr); // rien de publié avant le traitement

    REQUIRE (manager.waitUntilIdle());
    const auto* slots = manager.acquireSlots();

    const auto* flex = slots->flexSample (3);
    REQUIRE (flex != nullptr);
    CHECK (flex->numFrames() == 2000);
    CHECK (flex->sampleRate() == 48000.0);

    const auto* stat = slots->staticSample (kNumStaticSlots - 1);
    REQUIRE (stat != nullptr);
    CHECK (stat->numFrames() == 2000);
    CHECK (stat->preloadFrames() == 2000); // plus court que le preload par défaut

    const auto status = manager.status (SlotKind::Flex, 3);
    CHECK (status.state == SlotState::Ready);
    CHECK (status.numChannels == 2);
    CHECK (status.numFrames == 2000);
    CHECK (status.file == file);
    CHECK (manager.status (SlotKind::Flex, 4).state == SlotState::Empty);
}

TEST_CASE ("Manager reports a failed load and empties the slot", "[core][sample][manager]")
{
    const test::TempDir dir ("manager_fail");
    const auto good = writeTestFile (dir, "good.wav", 1, 100);
    const auto bad = dir.write ("bad.wav", std::vector<std::uint8_t> (80, 1));
    SampleManager manager (manualConfig (std::make_shared<SampleCache>()));

    manager.loadFlex (0, good);
    manager.waitUntilIdle();
    REQUIRE (manager.acquireSlots()->flexSample (0) != nullptr);

    const auto versionBefore = manager.statusVersion();
    manager.loadFlex (0, bad);
    manager.loadStatic (0, dir.path() / "missing.aif");
    manager.waitUntilIdle();

    CHECK (manager.statusVersion() > versionBefore);
    CHECK (manager.status (SlotKind::Flex, 0).state == SlotState::Failed);
    CHECK_FALSE (manager.status (SlotKind::Flex, 0).error.empty());
    CHECK (manager.status (SlotKind::Static, 0).state == SlotState::Failed);
    CHECK (manager.acquireSlots()->flexSample (0) == nullptr);
}

TEST_CASE ("Latest request for a slot wins", "[core][sample][manager]")
{
    const test::TempDir dir ("manager_latest");
    const auto first = writeTestFile (dir, "first.wav", 1, 100);
    const auto second = writeTestFile (dir, "second.wav", 1, 300);
    auto cache = std::make_shared<SampleCache>();
    SampleManager manager (manualConfig (cache));

    manager.loadFlex (7, first);
    manager.loadFlex (7, second);
    manager.waitUntilIdle();

    const auto* sample = manager.acquireSlots()->flexSample (7);
    REQUIRE (sample != nullptr);
    CHECK (sample->numFrames() == 300);
    CHECK (cache->numDecodes() == 1); // la première demande, remplacée, n'a rien décodé
}

TEST_CASE ("Instances share cached samples and free them only off the audio thread", "[core][sample][manager]")
{
    const test::TempDir dir ("manager_shared");
    const auto file = writeTestFile (dir, "bass.wav", 2, 1000);
    const std::size_t bytes = 2 * 1000 * sizeof (float);
    auto cache = std::make_shared<SampleCache>();
    SampleManager a (manualConfig (cache));
    SampleManager b (manualConfig (cache));

    a.loadFlex (0, file);
    b.loadFlex (5, file);
    a.waitUntilIdle();
    b.waitUntilIdle();

    CHECK (a.acquireSlots()->flexSample (0) == b.acquireSlots()->flexSample (5));
    CHECK (cache->numDecodes() == 1);
    CHECK (cache->bytesInUse() == bytes);

    // A décharge : son audio tient encore l'ancien tableau, rien n'est libéré.
    a.unload (SlotKind::Flex, 0);
    a.waitUntilIdle();
    a.serviceStreams();
    CHECK (a.status (SlotKind::Flex, 0).state == SlotState::Empty);

    // L'audio de A passe au nouveau tableau : l'ancien est rendu, pas détruit.
    const SampleSlotTable* slots = nullptr;
    std::size_t audioAllocations = 0;
    {
        test::ScopedAllocationCounter counter;
        slots = a.acquireSlots();
        audioAllocations = counter.allocations();
    }
    CHECK (audioAllocations == 0);
    CHECK (slots->flexSample (0) == nullptr);

    a.serviceStreams(); // ramassage hors audio ; B tient toujours le sample
    CHECK (cache->bytesInUse() == bytes);
    CHECK (b.acquireSlots()->flexSample (5) != nullptr);

    b.unload (SlotKind::Flex, 5);
    b.waitUntilIdle();
    b.acquireSlots();
    CHECK (cache->numLoaded() == 1); // pas encore ramassé
    b.serviceStreams();
    CHECK (cache->numLoaded() == 0);
    CHECK (cache->bytesInUse() == 0);
}

TEST_CASE ("Audio path neither blocks nor allocates during a load", "[core][sample][manager][realtime]")
{
    const test::TempDir dir ("manager_realtime");
    const auto flexFile = writeTestFile (dir, "long.wav", 2, 48000);
    const auto staticFile = writeTestFile (dir, "stream.wav", 2, 96000);

    auto cache = std::make_shared<SampleCache>();
    SampleManagerConfig config;
    config.cache = cache;
    SampleManager manager (config); // threads de chargement et de streaming réels

    manager.loadStatic (0, staticFile);
    REQUIRE (manager.waitUntilIdle());

    // Le décodage Flex restera bloqué dans le thread de chargement tant que le test le retient.
    std::atomic<bool> decoding { false };
    std::atomic<bool> release { false };
    cache->setDecodeHook ([&] (const std::filesystem::path&)
    {
        decoding = true;

        while (! release)
            std::this_thread::sleep_for (std::chrono::milliseconds (1));
    });

    manager.loadFlex (0, flexFile);

    while (! decoding)
        std::this_thread::yield();

    constexpr int kBlock = 256;
    std::vector<float> left (kBlock), right (kBlock);
    float* out[] = { left.data(), right.data() };

    std::size_t allocations = 0;
    bool flexVisible = false;
    bool staticVisible = true;
    auto slowest = std::chrono::steady_clock::duration::zero();

    {
        test::ScopedAllocationCounter counter;
        auto& stream = manager.stream (0);

        for (int block = 0; block < 400; ++block)
        {
            const auto start = std::chrono::steady_clock::now();
            const auto* slots = manager.acquireSlots();

            if (block == 0)
                stream.start (slots->staticSample (0), 0);

            flexVisible = flexVisible || slots->flexSample (0) != nullptr;
            staticVisible = staticVisible && slots->staticSample (0) != nullptr;
            stream.read (out, 2, kBlock);
            slowest = std::max (slowest, std::chrono::steady_clock::now() - start);
        }

        allocations = counter.allocations();
    }

    CHECK (allocations == 0);
    CHECK_FALSE (flexVisible);   // chargement toujours en cours : pas de sample, pas d'attente
    CHECK (staticVisible);
    CHECK (decoding);
    CHECK (slowest < std::chrono::milliseconds (100)); // le chargement est bloqué : une attente ne finirait pas

    release = true;
    REQUIRE (manager.waitUntilIdle());

    {
        test::ScopedAllocationCounter counter;
        flexVisible = manager.acquireSlots()->flexSample (0) != nullptr;
        allocations = counter.allocations();
    }

    CHECK (allocations == 0);
    CHECK (flexVisible);
    CHECK (manager.status (SlotKind::Flex, 0).state == SlotState::Ready);
}
