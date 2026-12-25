#pragma once

#include <cstddef>

namespace decatrack::test
{
    // Compte les allocations dynamiques (operator new, toutes variantes) faites par le thread
    // courant pendant la durée de vie de l'objet. Sert à vérifier la règle « zéro allocation
    // sur le thread audio ». Les opérateurs globaux sont remplacés dans AllocationTracker.cpp.
    class ScopedAllocationCounter
    {
    public:
        ScopedAllocationCounter() noexcept;
        ~ScopedAllocationCounter() noexcept;

        ScopedAllocationCounter (const ScopedAllocationCounter&) = delete;
        ScopedAllocationCounter& operator= (const ScopedAllocationCounter&) = delete;

        std::size_t allocations() const noexcept;

    private:
        std::size_t startCount;
        bool wasArmed;
    };
}
