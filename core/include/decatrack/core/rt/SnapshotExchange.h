#pragma once

#include "SpscFifo.h"

#include <atomic>
#include <cstddef>
#include <memory>

namespace decatrack::rt
{
    // Échange d'états immuables entre un thread écrivain (UI / message) et le thread audio.
    //
    // Écrivain : publish (std::make_unique<T> (...)) construit un nouvel état complet et le publie.
    //            collectGarbage() détruit les anciens états que le thread audio a rendus.
    // Audio    : acquireLatest() renvoie le dernier état publié (ou le précédent s'il n'y a rien
    //            de nouveau). Sans verrou, sans allocation, sans destruction sur le thread audio.
    //
    // Le pointeur rendu par acquireLatest() reste valide jusqu'au prochain appel à acquireLatest()
    // sur le thread audio. Un seul thread écrivain et un seul thread lecteur.
    template <typename T>
    class SnapshotExchange
    {
    public:
        // retiredCapacity : nombre d'anciens états que l'audio peut rendre avant que l'écrivain
        // n'appelle collectGarbage(). Si la file est pleine, l'audio garde l'état courant
        // et prend le nouveau au bloc suivant (aucune perte, seulement du retard).
        explicit SnapshotExchange (std::size_t retiredCapacity = 64)
            : retired (retiredCapacity)
        {
        }

        ~SnapshotExchange()
        {
            // Les deux threads doivent être arrêtés à ce stade.
            delete pending.exchange (nullptr, std::memory_order_acquire);
            delete current;
            collectGarbage();
        }

        SnapshotExchange (const SnapshotExchange&) = delete;
        SnapshotExchange& operator= (const SnapshotExchange&) = delete;

        // Thread écrivain. Un état publié mais jamais lu par l'audio est remplacé et détruit ici.
        void publish (std::unique_ptr<T> next)
        {
            T* replaced = pending.exchange (next.release(), std::memory_order_acq_rel);
            delete replaced;
            collectGarbage();
        }

        // Thread écrivain. Comme publish(), mais sans ramasser les états rendus : le ramassage est
        // alors confié à un autre thread, toujours le même, qui appelle collectGarbage().
        void publishWithoutCollecting (std::unique_ptr<T> next)
        {
            delete pending.exchange (next.release(), std::memory_order_acq_rel); // jamais vu par l'audio
        }

        // Thread écrivain (ou thread ramasseur unique). Détruit les états rendus par le thread audio ;
        // renvoie leur nombre.
        std::size_t collectGarbage()
        {
            return collectGarbage ([] {});
        }

        // Variante : beforeDestroy() est appelé après le retrait des états rendus et avant leur
        // destruction (s'il y en a). Tout ce que l'audio a publié avant de rendre ces états (dans
        // d'autres files SPSC, par exemple) est alors visible : on peut en tenir compte avant de
        // détruire ce qu'ils référencent.
        template <typename Hook>
        std::size_t collectGarbage (Hook&& beforeDestroy)
        {
            T* batch[kCollectBatch] {};
            std::size_t total = 0;

            for (;;)
            {
                std::size_t count = 0;

                while (count < kCollectBatch && retired.tryPop (batch[count]))
                    ++count;

                if (count == 0)
                    return total;

                beforeDestroy();

                for (std::size_t i = 0; i < count; ++i)
                    delete batch[i];

                total += count;
            }
        }

        // Thread audio.
        const T* acquireLatest() noexcept
        {
            // Rendre l'ancien état demande une place dans la file : sans place, on garde l'actuel.
            if (current != nullptr && retired.freeSpaceForProducer() == 0)
                return current;

            if (T* next = pending.exchange (nullptr, std::memory_order_acq_rel))
            {
                if (current != nullptr)
                    retired.tryPush (current); // place vérifiée ci-dessus : ne peut pas échouer

                current = next;
            }

            return current;
        }

    private:
        static constexpr std::size_t kCollectBatch = 32;

        std::atomic<T*> pending { nullptr };
        T* current = nullptr;    // propriété du thread audio
        SpscFifo<T*> retired;    // audio -> écrivain
    };
}
