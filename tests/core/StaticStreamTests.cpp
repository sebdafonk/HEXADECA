#include <catch2/catch_test_macros.hpp>

#include "AllocationTracker.h"
#include "AudioFileBuilder.h"

#include <decatrack/core/sample/SampleManager.h>

#include <algorithm>
#include <vector>

using namespace decatrack;
using namespace decatrack::sample;
using decatrack::test::Container;

namespace
{
    // Gestionnaire manuel avec un petit preload et de petits blocs, pour exercer le streaming.
    struct StreamFixture
    {
        explicit StreamFixture (const std::string& name, int numChannels = 2, std::int64_t numFrames = 10000)
            : dir (name),
              manager (makeConfig())
        {
            file = dir.write ("loop.aif", test::buildAudioFile (test::makeTestSignal (numChannels, numFrames),
                                                                { Container::Aiff, 24, false, "", 44100.0 }));
            manager.loadFlex (0, file);
            manager.loadStatic (0, file);
            manager.waitUntilIdle();
            slots = manager.acquireSlots();
        }

        static SampleManagerConfig makeConfig()
        {
            SampleManagerConfig config;
            config.cache = std::make_shared<SampleCache>();
            config.startThreads = false;
            config.staticPreloadFrames = 1000;
            config.stream.blockFrames = 256;
            config.stream.numBlocks = 4;
            return config;
        }

        const SampleData& flex() const { return *slots->flexSample (0); }
        const StaticSample* stat() const { return slots->staticSample (0); }
        StaticStream& stream() { return manager.stream (0); }

        // Lit n trames (stéréo) ; compte les allocations du seul appel read().
        std::vector<float> read (int n, int channel = 0)
        {
            std::vector<float> left (static_cast<std::size_t> (n)), right (static_cast<std::size_t> (n));
            float* out[] = { left.data(), right.data() };
            {
                test::ScopedAllocationCounter counter;
                stream().read (out, 2, n);
                readAllocations += counter.allocations();
            }
            return channel == 0 ? left : right;
        }

        test::TempDir dir;
        std::filesystem::path file;
        SampleManager manager;
        const SampleSlotTable* slots = nullptr;
        std::size_t readAllocations = 0;
    };

    bool matchesFlex (const std::vector<float>& got, const SampleData& flex, int channel, std::int64_t startFrame)
    {
        for (std::size_t i = 0; i < got.size(); ++i)
            if (got[i] != flex.audio.sample (channel, startFrame + static_cast<std::int64_t> (i)))
                return false;

        return true;
    }
}

TEST_CASE ("Static streaming equals flex loading sample for sample", "[core][sample][stream]")
{
    for (const std::int64_t startFrame : { std::int64_t { 0 }, std::int64_t { 500 }, std::int64_t { 3333 } })
    {
        INFO ("start " << startFrame);
        StreamFixture f ("stream_equal");
        REQUIRE (f.stat() != nullptr);
        REQUIRE (f.stream().start (f.stat(), startFrame));

        std::vector<float> left, right;
        const int sizes[] = { 64, 100, 37, 256, 511, 1 };
        int call = 0;

        while (static_cast<std::int64_t> (left.size()) < f.flex().numFrames() - startFrame)
        {
            f.manager.serviceStreams(); // le thread de streaming passe entre deux blocs audio
            const int n = sizes[call++ % 6];
            const auto l = f.read (n, 0);
            left.insert (left.end(), l.begin(), l.end());
        }

        left.resize (static_cast<std::size_t> (f.flex().numFrames() - startFrame));
        CHECK (matchesFlex (left, f.flex(), 0, startFrame));
        CHECK (f.stream().underrunFrames() == 0);
        CHECK (f.readAllocations == 0);

        // Canal droit, relu depuis le début.
        f.stream().start (f.stat(), startFrame);

        while (static_cast<std::int64_t> (right.size()) < f.flex().numFrames() - startFrame)
        {
            f.manager.serviceStreams();
            const auto r = f.read (200, 1);
            right.insert (right.end(), r.begin(), r.end());
        }

        right.resize (left.size());
        CHECK (matchesFlex (right, f.flex(), 1, startFrame));
        CHECK (f.stream().underrunFrames() == 0);
    }
}

TEST_CASE ("Static stream of a mono file feeds both channels", "[core][sample][stream]")
{
    StreamFixture f ("stream_mono", 1, 3000);
    f.stream().start (f.stat(), 0);

    for (std::int64_t pos = 0; pos < 3000; pos += 300)
    {
        f.manager.serviceStreams();
        const auto l = f.read (300, 0);
        CHECK (matchesFlex (l, f.flex(), 0, pos));
    }

    CHECK (f.stream().underrunFrames() == 0);
}

TEST_CASE ("Static stream underrun gives silence and counts without blocking", "[core][sample][stream]")
{
    StreamFixture f ("stream_underrun");
    f.stream().start (f.stat(), 0);

    // Aucun passage du thread de streaming : le preload (1000 trames) est joué, puis silence.
    CHECK (matchesFlex (f.read (1000), f.flex(), 0, 0));
    CHECK (f.stream().underrunFrames() == 0);

    const auto silence = f.read (500);
    CHECK (std::all_of (silence.begin(), silence.end(), [] (float x) { return x == 0.0f; }));
    CHECK (f.stream().underrunFrames() == 500);
    CHECK (f.stream().underrunEvents() == 1);
    CHECK (f.stream().position() == 1500); // le flux reste calé sur le temps
    CHECK (f.stream().isPlaying());

    // Le thread de streaming rattrape : la lecture reprend à la bonne position.
    for (int i = 0; i < 4; ++i)
        f.manager.serviceStreams(); // blocs périmés rendus puis relus

    std::vector<float> resumed;

    for (int i = 0; i < 10; ++i)
    {
        f.manager.serviceStreams();
        const auto part = f.read (100);
        resumed.insert (resumed.end(), part.begin(), part.end());
    }

    // Les premiers blocs (1000..1500) étaient en retard ; dès qu'un bloc couvre la position, le son revient.
    const auto firstSound = static_cast<std::int64_t> (std::find_if (resumed.begin(), resumed.end(),
                                                                       [] (float x) { return x != 0.0f; }) - resumed.begin());
    REQUIRE (firstSound < static_cast<std::int64_t> (resumed.size()));
    const std::vector<float> tail (resumed.begin() + firstSound, resumed.end());
    CHECK (matchesFlex (tail, f.flex(), 0, 1500 + firstSound));

    const auto eventsAfter = f.stream().underrunEvents();
    CHECK (eventsAfter <= 2);
    CHECK (f.readAllocations == 0);
}

TEST_CASE ("Static stream restart discards stale blocks", "[core][sample][stream]")
{
    StreamFixture f ("stream_restart");
    f.stream().start (f.stat(), 4000);
    f.manager.serviceStreams();
    CHECK (matchesFlex (f.read (300), f.flex(), 0, 4000));

    // Nouveau départ : les blocs déjà lus pour 4300.. ne doivent pas être joués.
    f.stream().start (f.stat(), 6000);
    f.manager.serviceStreams();
    CHECK (matchesFlex (f.read (700), f.flex(), 0, 6000));

    // Retour dans le preload : son immédiat, sans passage du thread de streaming.
    f.stream().start (f.stat(), 10);
    CHECK (matchesFlex (f.read (900), f.flex(), 0, 10));
    CHECK (f.stream().underrunFrames() == 0);
}

TEST_CASE ("Static stream keeps its sample alive after the slot is unloaded", "[core][sample][stream]")
{
    StreamFixture f ("stream_lifetime");
    const auto* playing = f.stat();
    f.stream().start (playing, 0);
    f.manager.serviceStreams();
    CHECK (f.stream().ownedSample() == playing);

    f.manager.unload (SlotKind::Static, 0);
    f.manager.waitUntilIdle();
    f.slots = f.manager.acquireSlots(); // l'audio rend l'ancien tableau (ses pointeurs ne valent plus)
    CHECK (f.slots->staticSample (0) == nullptr);
    f.manager.serviceStreams(); // ancien tableau détruit ; le flux tient encore le sample

    CHECK (f.stream().ownedSample() == playing);
    CHECK (matchesFlex (f.read (2000), f.flex(), 0, 0));

    f.stream().stop();
    f.manager.serviceStreams();
    CHECK (f.stream().ownedSample() == nullptr); // dernière référence lâchée hors audio
    CHECK_FALSE (f.stream().isPlaying());
}

TEST_CASE ("Static stream stops with silence at the end of the file", "[core][sample][stream]")
{
    StreamFixture f ("stream_end", 2, 1200);
    f.stream().start (f.stat(), 900);

    for (int i = 0; i < 3; ++i)
        f.manager.serviceStreams();

    const auto out = f.read (500);
    const std::vector<float> head (out.begin(), out.begin() + 300);
    CHECK (matchesFlex (head, f.flex(), 0, 900));
    CHECK (std::all_of (out.begin() + 300, out.end(), [] (float x) { return x == 0.0f; }));
    CHECK_FALSE (f.stream().isPlaying());
    CHECK (f.stream().underrunFrames() == 0);

    f.manager.serviceStreams();
    CHECK (f.stream().ownedSample() == nullptr);
}

TEST_CASE ("A play region gives contiguous runs of file frames", "[core][sample][stream][staticloop]")
{
    for (int variant = 0; variant < 8; ++variant)
    {
        PlayRegion region { 100, 23, 7, (variant & 4) == 0, (variant & 1) != 0, (variant & 6) == 2 };

        for (std::int64_t v = 0; v < std::min<std::int64_t> (region.end(), 200); ++v)
        {
            INFO ("variant " << variant << " v " << v);
            const auto run = region.run (v);
            REQUIRE (run.count >= 1);
            REQUIRE (run.backwards == region.readsBackwards (v));

            for (std::int64_t k = 0; k < std::min<std::int64_t> (run.count, region.end() - v); ++k)
            {
                const auto frame = run.backwards ? run.first - k : run.first + k;
                REQUIRE (region.fileFrame (v + k) == frame);
                REQUIRE (frame >= 100);
                REQUIRE (frame < 123);
            }
        }
    }
}

TEST_CASE ("A static stream that falls behind gives counted silence in reverse", "[core][sample][stream][staticloop]")
{
    StreamFixture f ("stream_reverse_underrun"); // 10000 trames, 1000 en mémoire à chaque bout
    const auto frame = [&f] (std::int64_t i) { return f.flex().audio.sample (0, i); };

    REQUIRE (f.stream().start (f.stat(), PlayRegion { 0, 10000, 0, true, true, false }));

    // Aucun passage du thread de streaming : la fin du fichier est en mémoire, puis silence.
    auto out = f.read (1500);
    CHECK (out[0] == frame (9999));
    CHECK (out[999] == frame (9000));
    CHECK (std::all_of (out.begin() + 1000, out.end(), [] (float x) { return x == 0.0f; }));
    CHECK (f.stream().underrunFrames() == 500);
    CHECK (f.stream().underrunEvents() == 1);
    CHECK (f.stream().position() == 1500); // calé sur le temps

    f.manager.serviceStreams();
    out = f.read (500);
    CHECK (out[0] == frame (9999 - 1500));
    CHECK (out[499] == frame (9999 - 1999));
    CHECK (f.stream().underrunFrames() == 500);

    // Longtemps sans passage : silence, puis reprise au bon endroit, sans blocage.
    for (int i = 0; i < 20; ++i)
        f.read (1500);

    CHECK (f.stream().underrunFrames() > 500);

    for (int i = 0; i < 100; ++i)
    {
        f.manager.serviceStreams();
        out = f.read (200);
    }

    CHECK (out[0] == frame (9999 - (f.stream().position() - 200) % 10000));
    CHECK (f.readAllocations == 0);
}
