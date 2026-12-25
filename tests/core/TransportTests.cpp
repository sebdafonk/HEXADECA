#include <catch2/catch_test_macros.hpp>

#include <AllocationTracker.h>
#include <decatrack/core/Transport.h>

#include <cmath>
#include <cstdint>
#include <vector>

using namespace decatrack;
using decatrack::test::ScopedAllocationCounter;

namespace
{
    constexpr double kSixteenth = 0.25; // double-croche, en noires

    struct Tick
    {
        std::int64_t absoluteSample;
        std::int64_t index;
    };

    // Fait tourner l'horloge interne sur totalSamples, avec des tailles de bloc données par nextBlockSize.
    template <typename BlockSizeFn>
    std::vector<Tick> runInternal (double sampleRate, double bpm, std::int64_t totalSamples, BlockSizeFn nextBlockSize)
    {
        Transport transport;
        transport.prepare (sampleRate);
        transport.setInternalTempo (bpm);
        transport.setInternalPlaying (true);

        std::vector<Tick> ticks;
        std::int64_t blockStart = 0;

        while (blockStart < totalSamples)
        {
            const int n = nextBlockSize();
            transport.beginBlock (nullptr, n);
            transport.forEachGridTick (kSixteenth, [&] (int offset, std::int64_t index)
            {
                ticks.push_back ({ blockStart + offset, index });
            });
            blockStart += n;
        }

        return ticks;
    }
}

TEST_CASE ("Transport internal clock places sixteenths on exact samples", "[core][transport]")
{
    // 48 kHz, 120 BPM : une noire = 24000 échantillons, une double-croche = 6000.
    const auto ticks = runInternal (48000.0, 120.0, 48000 * 4, [] { return 512; });

    REQUIRE (ticks.size() == 32); // 4 s = 8 noires = 32 doubles-croches

    for (std::size_t k = 0; k < ticks.size(); ++k)
    {
        CHECK (ticks[k].index == static_cast<std::int64_t> (k));
        CHECK (ticks[k].absoluteSample == static_cast<std::int64_t> (k) * 6000);
    }
}

TEST_CASE ("Transport tick positions do not depend on block size", "[core][transport]")
{
    const auto reference = runInternal (44100.0, 133.0, 44100 * 10, [] { return 64; });

    std::uint32_t seed = 12345;
    const auto varied = runInternal (44100.0, 133.0, 44100 * 10, [&]
    {
        seed = seed * 1664525u + 1013904223u;   // pseudo-aléatoire déterministe
        return 1 + static_cast<int> ((seed >> 8) % 1024);
    });

    // Les deux rendus ne s'arrêtent pas exactement au même échantillon : comparer la partie commune.
    const auto common = std::min (reference.size(), varied.size());
    REQUIRE (common > 80);

    for (std::size_t k = 0; k < common; ++k)
    {
        CHECK (varied[k].index == reference[k].index);
        CHECK (varied[k].absoluteSample == reference[k].absoluteSample);
    }

    // Écart à la position théorique : au plus un demi-échantillon (arrondi).
    const double samplesPerSixteenth = 44100.0 * 60.0 / 133.0 * kSixteenth;

    for (std::size_t k = 0; k < common; ++k)
        CHECK (std::abs (reference[k].absoluteSample - static_cast<double> (k) * samplesPerSixteenth) <= 0.5 + 1.0e-6);
}

TEST_CASE ("Transport follows host without duplicate or missing ticks under jitter", "[core][transport][host]")
{
    Transport transport;
    transport.prepare (48000.0);

    constexpr int blockSize = 480;              // 10 ms
    const double ppqPerBlock = blockSize / 24000.0;
    std::vector<std::int64_t> indices;

    HostPosition host;
    host.isPlaying = true;
    host.bpm = 120.0;
    host.hasPpq = true;

    for (int block = 0; block < 400; ++block)
    {
        // Gigue de +/- 0.0004 noire (0.2 ms) sur la position annoncée.
        const double jitter = ((block * 7919) % 9 - 4) * 0.0001;
        // Premier et dernier blocs exacts, pour que le décompte attendu soit net.
        const bool exact = block == 0 || block == 399;
        host.ppqPosition = block * ppqPerBlock + (exact ? 0.0 : jitter);

        transport.beginBlock (&host, blockSize);
        CHECK_FALSE (transport.jumped());

        transport.forEachGridTick (kSixteenth, [&] (int offset, std::int64_t index)
        {
            CHECK (offset >= 0);
            CHECK (offset < blockSize);
            indices.push_back (index);
        });
    }

    // 400 blocs de 10 ms = 4 s = 32 doubles-croches, chacune exactement une fois.
    REQUIRE (indices.size() == 32);
    for (std::size_t k = 0; k < indices.size(); ++k)
        CHECK (indices[k] == static_cast<std::int64_t> (k));
}

TEST_CASE ("Transport detects host loop jump and replays the first step", "[core][transport][host]")
{
    Transport transport;
    transport.prepare (48000.0);

    HostPosition host;
    host.isPlaying = true;
    host.bpm = 120.0;
    host.hasPpq = true;

    std::vector<std::int64_t> indices;
    auto collect = [&] (int, std::int64_t index) { indices.push_back (index); };

    host.ppqPosition = 0.0;
    transport.beginBlock (&host, 512);
    CHECK (transport.justStarted());
    transport.forEachGridTick (kSixteenth, collect);

    host.ppqPosition = 512.0 / 24000.0;
    transport.beginBlock (&host, 512);
    CHECK_FALSE (transport.jumped());
    transport.forEachGridTick (kSixteenth, collect);

    host.ppqPosition = 0.0;                     // retour au début de la boucle
    transport.beginBlock (&host, 512);
    CHECK (transport.jumped());
    transport.forEachGridTick (kSixteenth, collect);

    REQUIRE (indices.size() == 2);
    CHECK (indices[0] == 0);
    CHECK (indices[1] == 0);
}

TEST_CASE ("Transport start and stop flags and no ticks while stopped", "[core][transport]")
{
    Transport transport;
    transport.prepare (48000.0);
    transport.setInternalTempo (120.0);

    int tickCount = 0;
    auto count = [&] (int, std::int64_t) { ++tickCount; };

    transport.beginBlock (nullptr, 256);
    CHECK_FALSE (transport.isPlaying());
    transport.forEachGridTick (kSixteenth, count);
    CHECK (tickCount == 0);

    transport.setInternalPlaying (true);
    transport.beginBlock (nullptr, 256);
    CHECK (transport.justStarted());
    CHECK (transport.getBlockStartPpq() == 0.0);
    transport.forEachGridTick (kSixteenth, count);
    CHECK (tickCount == 1);                     // pas 0, au tout premier échantillon

    transport.beginBlock (nullptr, 256);
    CHECK_FALSE (transport.justStarted());

    transport.setInternalPlaying (false);
    transport.beginBlock (nullptr, 256);
    CHECK (transport.justStopped());

    // Relancer repart de zéro.
    transport.setInternalPlaying (true);
    transport.beginBlock (nullptr, 256);
    CHECK (transport.getBlockStartPpq() == 0.0);
}

TEST_CASE ("Transport uses own counter when host gives no position", "[core][transport][host]")
{
    Transport transport;
    transport.prepare (48000.0);

    HostPosition host;
    host.isPlaying = true;
    host.bpm = 120.0;
    host.hasPpq = false;

    transport.beginBlock (&host, 24000);
    CHECK (transport.getBlockStartPpq() == 0.0);

    transport.beginBlock (&host, 24000);
    CHECK (transport.getBlockStartPpq() == 1.0);
    CHECK_FALSE (transport.jumped());
}

TEST_CASE ("Transport clamps invalid tempo", "[core][transport]")
{
    Transport transport;
    transport.prepare (48000.0);

    transport.setInternalTempo (1000.0);
    transport.beginBlock (nullptr, 64);
    CHECK (transport.getBpm() == Transport::kMaxBpm);

    transport.setInternalTempo (0.0);
    transport.beginBlock (nullptr, 64);
    CHECK (transport.getBpm() == Transport::kMinBpm);

    transport.setInternalTempo (std::nan (""));
    transport.beginBlock (nullptr, 64);
    CHECK (transport.getBpm() == 120.0);
}

TEST_CASE ("Transport block processing does not allocate", "[core][transport][alloc]")
{
    Transport transport;
    transport.prepare (48000.0);
    transport.setInternalPlaying (true);

    HostPosition host;
    host.isPlaying = true;
    host.hasPpq = true;

    int ticks = 0;
    ScopedAllocationCounter counter;

    for (int block = 0; block < 1000; ++block)
    {
        const bool useHost = (block / 100) % 2 == 1;
        host.ppqPosition = block * 512.0 / 24000.0;

        transport.beginBlock (useHost ? &host : nullptr, 512);
        transport.forEachGridTick (kSixteenth, [&] (int, std::int64_t) { ++ticks; });
        transport.forEachGridTick (1.0, [&] (int, std::int64_t) { ++ticks; }, 1);
    }

    CHECK (counter.allocations() == 0);
    CHECK (ticks > 0);
}
