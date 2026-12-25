#include <catch2/catch_test_macros.hpp>

#include <AllocationTracker.h>
#include <decatrack/core/rt/ObjectPool.h>

#include <set>
#include <vector>

using decatrack::rt::ObjectPool;
using decatrack::test::ScopedAllocationCounter;

namespace
{
    struct FakeVoice
    {
        int note = -1;
        float buffer[64] = {};
    };
}

TEST_CASE ("ObjectPool hands out distinct objects until exhausted", "[core][rt][pool]")
{
    ObjectPool<FakeVoice> pool (8);
    std::set<FakeVoice*> seen;

    REQUIRE (pool.capacity() == 8);
    REQUIRE (pool.available() == 8);

    for (int i = 0; i < 8; ++i)
    {
        auto* voice = pool.acquire();
        REQUIRE (voice != nullptr);
        CHECK (pool.isInUse (static_cast<std::size_t> (pool.indexOf (voice))));
        seen.insert (voice);
    }

    CHECK (seen.size() == 8);
    CHECK (pool.available() == 0);
    CHECK (pool.used() == 8);
    CHECK (pool.acquire() == nullptr);
}

TEST_CASE ("ObjectPool reuses released objects and rejects bad pointers", "[core][rt][pool]")
{
    ObjectPool<FakeVoice> pool (2);
    auto* a = pool.acquire();
    auto* b = pool.acquire();
    REQUIRE (a != nullptr);
    REQUIRE (b != nullptr);

    REQUIRE (pool.release (a));
    CHECK_FALSE (pool.release (a));         // double libération refusée
    CHECK (pool.available() == 1);

    FakeVoice outsider;
    CHECK_FALSE (pool.release (&outsider)); // objet étranger refusé
    CHECK_FALSE (pool.release (nullptr));
    CHECK (pool.indexOf (&outsider) == -1);

    CHECK (pool.acquire() == a);            // l'objet rendu est réutilisé
    CHECK (pool.available() == 0);
}

TEST_CASE ("ObjectPool acquire and release do not allocate", "[core][rt][pool][alloc]")
{
    ObjectPool<FakeVoice> pool (32);
    FakeVoice* held[32] = {};

    ScopedAllocationCounter counter;

    for (int round = 0; round < 100; ++round)
    {
        for (auto*& v : held)
            v = pool.acquire();

        for (auto* v : held)
            pool.release (v);
    }

    CHECK (counter.allocations() == 0);
    CHECK (pool.available() == 32);
}
