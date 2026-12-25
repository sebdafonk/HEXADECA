#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <type_traits>

namespace decatrack::rt
{
    // Pool d'objets préalloués, de capacité fixe, pour un seul thread (typiquement le thread audio).
    //
    // - Tous les objets sont construits dans le constructeur (hors thread audio).
    // - acquire / release sont en O(1), noexcept, sans allocation ni verrou.
    // - Les objets ne sont jamais détruits avant la pool : acquire rend un objet déjà construit,
    //   que l'appelant réinitialise lui-même (ex. voice.reset()).
    // - Pas thread-safe : acquire et release doivent être appelés depuis le même thread.
    template <typename T>
    class ObjectPool
    {
        static_assert (std::is_default_constructible_v<T>, "T doit être constructible par défaut");

    public:
        explicit ObjectPool (std::size_t capacity)
            : numObjects (capacity),
              objects (std::make_unique<T[]> (capacity)),
              freeStack (std::make_unique<std::uint32_t[]> (capacity)),
              inUse (std::make_unique<bool[]> (capacity))
        {
            // Pile des index libres : le premier acquis est l'objet 0.
            for (std::size_t i = 0; i < capacity; ++i)
            {
                freeStack[i] = static_cast<std::uint32_t> (capacity - 1 - i);
                inUse[i] = false;
            }

            numFree = capacity;
        }

        ObjectPool (const ObjectPool&) = delete;
        ObjectPool& operator= (const ObjectPool&) = delete;

        // Renvoie un objet libre, ou nullptr si la pool est épuisée.
        T* acquire() noexcept
        {
            if (numFree == 0)
                return nullptr;

            const auto index = freeStack[--numFree];
            inUse[index] = true;
            return &objects[index];
        }

        // Rend un objet obtenu par acquire. Un pointeur étranger ou déjà rendu est ignoré
        // (renvoie false) au lieu de corrompre la pool.
        bool release (T* object) noexcept
        {
            const auto index = indexOf (object);

            if (index < 0 || ! inUse[static_cast<std::size_t> (index)])
                return false;

            inUse[static_cast<std::size_t> (index)] = false;
            freeStack[numFree++] = static_cast<std::uint32_t> (index);
            return true;
        }

        // Index stable de l'objet dans la pool (-1 s'il n'en fait pas partie).
        std::ptrdiff_t indexOf (const T* object) const noexcept
        {
            const T* first = objects.get();

            if (object < first || object >= first + numObjects)
                return -1;

            return object - first;
        }

        // Accès direct par index (ex. parcourir toutes les voix, actives ou non).
        T& operator[] (std::size_t index) noexcept { return objects[index]; }
        const T& operator[] (std::size_t index) const noexcept { return objects[index]; }

        bool isInUse (std::size_t index) const noexcept { return inUse[index]; }

        std::size_t capacity() const noexcept { return numObjects; }
        std::size_t available() const noexcept { return numFree; }
        std::size_t used() const noexcept { return numObjects - numFree; }

    private:
        const std::size_t numObjects;
        std::unique_ptr<T[]> objects;
        std::unique_ptr<std::uint32_t[]> freeStack;
        std::unique_ptr<bool[]> inUse;
        std::size_t numFree = 0;
    };
}
