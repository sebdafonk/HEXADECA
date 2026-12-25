#pragma once

#include "../Constants.h"

#include <array>
#include <atomic>

namespace decatrack::mix
{
    // Vu-mètres crête du mixeur, publiés du thread audio vers l'UI par atomiques (sans verrou).
    //
    // Compteur m : 0..kNumTracks-1 = pistes (signal après fader, avant routage), kMainMeter = mix
    // principal (après master). L'audio garde la crête maximale depuis la dernière lecture ; l'UI la
    // prend (et la remet à zéro) avec takePeak, à son rythme, et fait elle-même la retombée.
    // Dépassement : crête au-dessus de 1 (0 dBFS), gardé jusqu'à clearClip (voyant à acquitter).
    class MixerMeters
    {
    public:
        static constexpr int kMainMeter = kNumTracks;
        static constexpr int kNumMeters = kNumTracks + 1;

        struct Peak
        {
            float left = 0.0f;
            float right = 0.0f;
        };

        // Thread audio : une fois par bloc et par compteur.
        void publish (int meter, float left, float right) noexcept
        {
            auto& m = meters[static_cast<std::size_t> (meter)];
            raise (m.left, left);
            raise (m.right, right);

            if (left > 1.0f || right > 1.0f)
                m.clipped.store (true, std::memory_order_relaxed);
        }

        // Thread UI.
        Peak takePeak (int meter) noexcept
        {
            auto& m = meters[static_cast<std::size_t> (meter)];
            return { m.left.exchange (0.0f, std::memory_order_relaxed), m.right.exchange (0.0f, std::memory_order_relaxed) };
        }

        bool clipped (int meter) const noexcept
        {
            return meters[static_cast<std::size_t> (meter)].clipped.load (std::memory_order_relaxed);
        }

        void clearClip (int meter) noexcept
        {
            meters[static_cast<std::size_t> (meter)].clipped.store (false, std::memory_order_relaxed);
        }

    private:
        struct Meter
        {
            std::atomic<float> left { 0.0f };
            std::atomic<float> right { 0.0f };
            std::atomic<bool> clipped { false };
        };

        static_assert (std::atomic<float>::is_always_lock_free, "vu-mètres sans verrou");

        static void raise (std::atomic<float>& peak, float value) noexcept
        {
            float previous = peak.load (std::memory_order_relaxed);

            while (value > previous && ! peak.compare_exchange_weak (previous, value, std::memory_order_relaxed))
            {
            }
        }

        std::array<Meter, kNumMeters> meters {};
    };
}
