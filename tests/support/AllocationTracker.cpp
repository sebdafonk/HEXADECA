// Remplacement des operator new / delete globaux de l'exécutable de tests, pour compter
// les allocations du thread courant pendant un ScopedAllocationCounter.

#include "AllocationTracker.h"

#include <cstdlib>
#include <new>

#if defined (_MSC_VER)
 #include <malloc.h>
#endif

namespace
{
    thread_local std::size_t threadAllocationCount = 0;
    thread_local bool threadCountingArmed = false;

    void noteAllocation() noexcept
    {
        if (threadCountingArmed)
            ++threadAllocationCount;
    }

    void* allocate (std::size_t size)
    {
        noteAllocation();

        if (void* p = std::malloc (size == 0 ? 1 : size))
            return p;

        throw std::bad_alloc();
    }

    void* allocateAligned (std::size_t size, std::align_val_t alignment)
    {
        noteAllocation();
        const auto align = static_cast<std::size_t> (alignment);

       #if defined (_MSC_VER)
        void* p = _aligned_malloc (size == 0 ? 1 : size, align);
       #else
        void* p = std::aligned_alloc (align, ((size + align - 1) / align) * align);
       #endif

        if (p == nullptr)
            throw std::bad_alloc();

        return p;
    }

    void freeAligned (void* p) noexcept
    {
       #if defined (_MSC_VER)
        _aligned_free (p);
       #else
        std::free (p);
       #endif
    }
}

namespace decatrack::test
{
    ScopedAllocationCounter::ScopedAllocationCounter() noexcept
        : startCount (threadAllocationCount), wasArmed (threadCountingArmed)
    {
        threadCountingArmed = true;
    }

    ScopedAllocationCounter::~ScopedAllocationCounter() noexcept
    {
        threadCountingArmed = wasArmed;
    }

    std::size_t ScopedAllocationCounter::allocations() const noexcept
    {
        return threadAllocationCount - startCount;
    }
}

// Variantes ordinaires.
void* operator new (std::size_t size) { return allocate (size); }
void* operator new[] (std::size_t size) { return allocate (size); }
void* operator new (std::size_t size, const std::nothrow_t&) noexcept
{
    try { return allocate (size); } catch (...) { return nullptr; }
}
void* operator new[] (std::size_t size, const std::nothrow_t&) noexcept
{
    try { return allocate (size); } catch (...) { return nullptr; }
}

void operator delete (void* p) noexcept { std::free (p); }
void operator delete[] (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }
void operator delete[] (void* p, std::size_t) noexcept { std::free (p); }
void operator delete (void* p, const std::nothrow_t&) noexcept { std::free (p); }
void operator delete[] (void* p, const std::nothrow_t&) noexcept { std::free (p); }

// Variantes alignées (C++17).
void* operator new (std::size_t size, std::align_val_t al) { return allocateAligned (size, al); }
void* operator new[] (std::size_t size, std::align_val_t al) { return allocateAligned (size, al); }
void* operator new (std::size_t size, std::align_val_t al, const std::nothrow_t&) noexcept
{
    try { return allocateAligned (size, al); } catch (...) { return nullptr; }
}
void* operator new[] (std::size_t size, std::align_val_t al, const std::nothrow_t&) noexcept
{
    try { return allocateAligned (size, al); } catch (...) { return nullptr; }
}

void operator delete (void* p, std::align_val_t) noexcept { freeAligned (p); }
void operator delete[] (void* p, std::align_val_t) noexcept { freeAligned (p); }
void operator delete (void* p, std::size_t, std::align_val_t) noexcept { freeAligned (p); }
void operator delete[] (void* p, std::size_t, std::align_val_t) noexcept { freeAligned (p); }
void operator delete (void* p, std::align_val_t, const std::nothrow_t&) noexcept { freeAligned (p); }
void operator delete[] (void* p, std::align_val_t, const std::nothrow_t&) noexcept { freeAligned (p); }
