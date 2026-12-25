#pragma once

#include <atomic>
#include <cstddef>
#include <memory>
#include <type_traits>
#include <utility>

namespace decatrack::rt
{
    // Taille de ligne de cache visée pour séparer les index du producteur et du consommateur.
    inline constexpr std::size_t kCacheLineSize = 64;

    // File circulaire lock-free à un seul producteur et un seul consommateur (SPSC).
    //
    // - La mémoire est allouée une fois, dans le constructeur (hors thread audio).
    // - tryPush / tryPop ne bloquent jamais, n'allouent jamais et sont noexcept :
    //   utilisables depuis le thread audio, côté producteur comme côté consommateur.
    // - Un seul thread a le droit d'appeler tryPush, un seul (autre) thread tryPop.
    //
    // La capacité demandée est arrondie à la puissance de 2 supérieure.
   #if defined (_MSC_VER)
    #pragma warning (push)
    #pragma warning (disable : 4324) // remplissage voulu : index sur des lignes de cache séparées
   #endif
    template <typename T>
    class SpscFifo
    {
        static_assert (std::is_nothrow_default_constructible_v<T>, "T doit être constructible sans exception");
        static_assert (std::is_nothrow_move_assignable_v<T>, "T doit être déplaçable sans exception");

    public:
        explicit SpscFifo (std::size_t minCapacity)
            : capacity (roundUpToPowerOfTwo (minCapacity < 2 ? 2 : minCapacity)),
              mask (capacity - 1),
              slots (std::make_unique<T[]> (capacity))
        {
        }

        SpscFifo (const SpscFifo&) = delete;
        SpscFifo& operator= (const SpscFifo&) = delete;

        // Producteur. Renvoie false si la file est pleine (l'élément n'est pas inséré).
        bool tryPush (T value) noexcept
        {
            const auto write = writeIndex.load (std::memory_order_relaxed);

            if (write - cachedReadIndex == capacity)
            {
                cachedReadIndex = readIndex.load (std::memory_order_acquire);

                if (write - cachedReadIndex == capacity)
                    return false;
            }

            slots[write & mask] = std::move (value);
            writeIndex.store (write + 1, std::memory_order_release);
            return true;
        }

        // Consommateur. Renvoie false si la file est vide (out n'est pas modifié).
        bool tryPop (T& out) noexcept
        {
            const auto read = readIndex.load (std::memory_order_relaxed);

            if (read == cachedWriteIndex)
            {
                cachedWriteIndex = writeIndex.load (std::memory_order_acquire);

                if (read == cachedWriteIndex)
                    return false;
            }

            out = std::move (slots[read & mask]);
            readIndex.store (read + 1, std::memory_order_release);
            return true;
        }

        // Places libres vues par le producteur (exact côté producteur : le consommateur
        // ne peut qu'en libérer davantage).
        std::size_t freeSpaceForProducer() const noexcept
        {
            return capacity - (writeIndex.load (std::memory_order_relaxed)
                               - readIndex.load (std::memory_order_acquire));
        }

        // Nombre d'éléments en attente (indicatif si appelé hors des deux threads).
        std::size_t size() const noexcept
        {
            return writeIndex.load (std::memory_order_acquire) - readIndex.load (std::memory_order_acquire);
        }

        bool empty() const noexcept { return size() == 0; }
        std::size_t getCapacity() const noexcept { return capacity; }

    private:
        static constexpr std::size_t roundUpToPowerOfTwo (std::size_t n) noexcept
        {
            std::size_t p = 1;
            while (p < n)
                p <<= 1;
            return p;
        }

        const std::size_t capacity;
        const std::size_t mask;
        std::unique_ptr<T[]> slots;

        // Index du producteur et sa copie locale de l'index de lecture.
        alignas (kCacheLineSize) std::atomic<std::size_t> writeIndex { 0 };
        std::size_t cachedReadIndex = 0;

        // Index du consommateur et sa copie locale de l'index d'écriture.
        alignas (kCacheLineSize) std::atomic<std::size_t> readIndex { 0 };
        std::size_t cachedWriteIndex = 0;
    };
   #if defined (_MSC_VER)
    #pragma warning (pop)
   #endif
}
