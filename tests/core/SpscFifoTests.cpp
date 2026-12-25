#include <catch2/catch_test_macros.hpp>

#include <AllocationTracker.h>
#include <decatrack/core/rt/SpscFifo.h>

#include <cstdint>
#include <thread>

using decatrack::rt::SpscFifo;
using decatrack::test::ScopedAllocationCounter;

TEST_CASE ("SpscFifo capacity rounds up to power of two", "[core][rt][fifo]")
{
    CHECK (SpscFifo<int> (1).getCapacity() == 2);
    CHECK (SpscFifo<int> (100).getCapacity() == 128);
    CHECK (SpscFifo<int> (256).getCapacity() == 256);
}

TEST_CASE ("SpscFifo keeps order and reports full and empty", "[core][rt][fifo]")
{
    SpscFifo<int> fifo (4);
    int out = -1;

    REQUIRE (fifo.empty());
    REQUIRE_FALSE (fifo.tryPop (out));
    CHECK (out == -1);

    for (int i = 0; i < 4; ++i)
        REQUIRE (fifo.tryPush (i));

    CHECK (fifo.size() == 4);
    CHECK (fifo.freeSpaceForProducer() == 0);
    CHECK_FALSE (fifo.tryPush (99));

    for (int i = 0; i < 4; ++i)
    {
        REQUIRE (fifo.tryPop (out));
        CHECK (out == i);
    }

    CHECK (fifo.empty());

    // Passage du bouclage des index.
    for (int round = 0; round < 10; ++round)
    {
        REQUIRE (fifo.tryPush (round));
        REQUIRE (fifo.tryPop (out));
        CHECK (out == round);
    }
}

TEST_CASE ("SpscFifo push and pop do not allocate", "[core][rt][fifo][alloc]")
{
    SpscFifo<int> fifo (64);
    int out = 0;

    ScopedAllocationCounter counter;

    for (int i = 0; i < 1000; ++i)
    {
        fifo.tryPush (i);
        fifo.tryPop (out);
    }

    CHECK (counter.allocations() == 0);
}

TEST_CASE ("SpscFifo transfers a million values between two threads", "[core][rt][fifo][thread]")
{
    constexpr std::uint32_t count = 1'000'000;
    SpscFifo<std::uint32_t> fifo (256);
    std::size_t producerAllocations = 0;

    std::thread producer ([&]
    {
        ScopedAllocationCounter counter;

        for (std::uint32_t i = 0; i < count; )
            if (fifo.tryPush (i))
                ++i;

        producerAllocations = counter.allocations();
    });

    std::uint32_t expected = 0;
    bool inOrder = true;
    std::uint32_t value = 0;

    while (expected < count)
    {
        if (fifo.tryPop (value))
        {
            inOrder = inOrder && (value == expected);
            ++expected;
        }
    }

    producer.join();

    CHECK (inOrder);
    CHECK (expected == count);
    CHECK (fifo.empty());
    CHECK (producerAllocations == 0);
}

// Garde-fou : le compteur doit réellement voir une allocation, sinon les tests « 0 allocation » ne prouvent rien.
TEST_CASE ("AllocationTracker detects allocations", "[support][alloc]")
{
    ScopedAllocationCounter counter;
    int* volatile p = new int (42);              // volatile : empêche le compilateur d'élider la paire new/delete
    std::uint32_t* volatile q = new std::uint32_t[16];
    delete p;
    delete[] q;
    CHECK (counter.allocations() == 2);
}
