#pragma once

#include "../Constants.h"
#include "../model/Project.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>

namespace decatrack::live
{
    // Pistes qu'une part du projet met en machine Pickup (bit t = piste t).
    std::uint32_t pickupTracks (const model::Project& project) noexcept;

    // Tampons des loopers (module 2.10) : alloués hors du thread audio, seulement pour les pistes
    // Pickup, et jamais libérés tant que l'audio tourne (le pointeur publié reste valable). Un
    // changement de capacité (prepare, audio arrêté) les réalloue.
    class LooperMemory
    {
    public:
        // Hors audio, audio arrêté. Trames par tampon ; autre valeur : boucles perdues.
        void setCapacity (std::int64_t newFrames);
        // Hors audio, tout thread : alloue les tampons manquants des pistes du masque.
        void reserve (std::uint32_t trackMask);

        // Thread audio : nullptr tant que la piste n'a pas de tampon (2 x capacity() échantillons).
        float* data (int track) const noexcept { return published[static_cast<std::size_t> (track)].load (std::memory_order_acquire); }
        std::int64_t capacity() const noexcept { return frames.load (std::memory_order_relaxed); }

        // Tout thread : RAM des tampons alloués, en octets (memory meter de l'interface).
        std::size_t bytes() const noexcept
        {
            std::size_t tracks = 0;

            for (const auto& buffer : published)
                tracks += buffer.load (std::memory_order_acquire) != nullptr ? 1u : 0u;

            return tracks * 2u * static_cast<std::size_t> (capacity()) * sizeof (float);
        }

    private:
        void allocate(); // verrou pris

        std::mutex mutex;
        std::uint32_t wanted = 0;
        std::atomic<std::int64_t> frames { 0 };
        std::array<std::unique_ptr<float[]>, kNumTracks> storage {};
        std::array<std::atomic<float*>, kNumTracks> published {};
    };
}
