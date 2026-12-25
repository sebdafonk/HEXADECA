#include <catch2/catch_test_macros.hpp>

#include <AllocationTracker.h>
#include <decatrack/core/rt/SnapshotExchange.h>

#include <atomic>
#include <memory>
#include <thread>

using decatrack::rt::SnapshotExchange;
using decatrack::test::ScopedAllocationCounter;

namespace
{
    std::atomic<int> liveStates { 0 };

    struct State
    {
        explicit State (int v) : value (v) { liveStates.fetch_add (1); }
        ~State() { liveStates.fetch_sub (1); }

        int value;
        int payload[128] = {};
    };
}

TEST_CASE ("SnapshotExchange returns null before first publish", "[core][rt][snapshot]")
{
    SnapshotExchange<State> exchange;
    CHECK (exchange.acquireLatest() == nullptr);
}

TEST_CASE ("SnapshotExchange gives the latest state and recycles old ones", "[core][rt][snapshot]")
{
    liveStates = 0;

    {
        SnapshotExchange<State> exchange;

        exchange.publish (std::make_unique<State> (1));
        const State* s = exchange.acquireLatest();
        REQUIRE (s != nullptr);
        CHECK (s->value == 1);

        // Rien de nouveau : même état.
        CHECK (exchange.acquireLatest() == s);

        // Deux publications avant lecture : seule la dernière est vue, l'autre est détruite tout de suite.
        exchange.publish (std::make_unique<State> (2));
        exchange.publish (std::make_unique<State> (3));
        CHECK (liveStates == 2);

        s = exchange.acquireLatest();
        REQUIRE (s != nullptr);
        CHECK (s->value == 3);

        // L'état 1 a été rendu par l'audio ; l'écrivain le détruit.
        CHECK (exchange.collectGarbage() == 1);
        CHECK (liveStates == 1);
    }

    CHECK (liveStates == 0);
}

TEST_CASE ("SnapshotExchange acquireLatest does not allocate or free", "[core][rt][snapshot][alloc]")
{
    SnapshotExchange<State> exchange (8);
    exchange.publish (std::make_unique<State> (1));
    exchange.publish (std::make_unique<State> (2));

    {
        ScopedAllocationCounter counter;
        const int before = liveStates.load();

        const State* s = exchange.acquireLatest();

        CHECK (s != nullptr);
        CHECK (counter.allocations() == 0);
        CHECK (liveStates.load() == before); // aucune destruction côté audio
    }
}

TEST_CASE ("SnapshotExchange survives concurrent writer and reader", "[core][rt][snapshot][thread]")
{
    liveStates = 0;

    {
        // File des états rendus minuscule : force le cas « file pleine » côté audio.
        SnapshotExchange<State> exchange (2);
        std::atomic<bool> done { false };
        constexpr int numPublishes = 20000;

        std::thread writer ([&]
        {
            for (int i = 1; i <= numPublishes; ++i)
                exchange.publish (std::make_unique<State> (i));

            done = true;
        });

        int lastSeen = 0;
        bool monotonic = true;
        std::size_t readerAllocations = 0;

        {
            ScopedAllocationCounter counter;

            while (! done.load() || lastSeen < numPublishes)
            {
                if (const State* s = exchange.acquireLatest())
                {
                    monotonic = monotonic && s->value >= lastSeen;
                    lastSeen = s->value;
                }
            }

            readerAllocations = counter.allocations();
        }

        writer.join();
        exchange.collectGarbage();

        CHECK (monotonic);
        CHECK (lastSeen == numPublishes);
        CHECK (readerAllocations == 0);
    }

    CHECK (liveStates == 0);
}
