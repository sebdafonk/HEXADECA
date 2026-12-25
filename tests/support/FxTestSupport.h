#pragma once

#include <decatrack/core/fx/FxKnobs.h>
#include <decatrack/core/fx/FxSlot.h>

#include <algorithm>
#include <cstdint>
#include <memory>
#include <vector>

// Aides des tests des slots d'effet (module 2.6) : signaux stéréo, rendu d'un slot par blocs avec
// des changements de réglages datés.
namespace decatrack::test::fxslot
{
    using fx::FxType;

    constexpr double kRate = 48000.0;

    struct Stereo
    {
        std::vector<float> left, right;
    };

    // Bruit déterministe sur numSamples échantillons, puis silence jusqu'à total.
    inline Stereo noiseBurst (int numSamples, int total, float level = 0.5f)
    {
        Stereo s { std::vector<float> (static_cast<std::size_t> (total)), std::vector<float> (static_cast<std::size_t> (total)) };
        std::uint32_t seed = 7u;

        for (int i = 0; i < numSamples && i < total; ++i)
        {
            seed = seed * 1664525u + 1013904223u;
            s.left[static_cast<std::size_t> (i)] = level * static_cast<float> (static_cast<double> (seed >> 8) / 16777216.0 - 0.5);
            seed = seed * 1664525u + 1013904223u;
            s.right[static_cast<std::size_t> (i)] = level * static_cast<float> (static_cast<double> (seed >> 8) / 16777216.0 - 0.5);
        }

        return s;
    }

    inline fx::FxSlotSettings settingsFor (FxType type)
    {
        return { type, fx::fxDefaultKnobs (type) };
    }

    // Un changement de réglages daté (échantillon), appliqué avant cet échantillon.
    struct Change
    {
        int at;
        fx::FxSlotSettings settings;
        fx::FxKnobValues modulation {};
        bool modulate = false;
    };

    // Rend signal par le slot, en blocs de tailles blockSizes (cycliques), coupés aux changements.
    inline Stereo runSlot (fx::FxSlot& slot, Stereo signal, const std::vector<int>& blockSizes, const std::vector<Change>& changes = {})
    {
        const int total = static_cast<int> (signal.left.size());
        int position = 0;
        std::size_t block = 0, next = 0;

        while (position < total)
        {
            while (next < changes.size() && changes[next].at <= position)
            {
                slot.set (changes[next].settings);

                if (changes[next].modulate)
                    slot.setModulation (changes[next].modulation, 32);

                ++next;
            }

            int n = std::min (blockSizes[block++ % blockSizes.size()], total - position);

            if (next < changes.size())
                n = std::min (n, changes[next].at - position);

            slot.process (signal.left.data() + position, signal.right.data() + position, n);
            position += n;
        }

        return signal;
    }

    inline std::unique_ptr<fx::FxSlot> makeSlot (FxType type)
    {
        auto slot = std::make_unique<fx::FxSlot>();
        slot->prepare (kRate);
        slot->set (settingsFor (type));
        return slot;
    }

    constexpr FxType kAllTypes[] = { FxType::Delay, FxType::Reverb, FxType::Chorus, FxType::Phaser,
                                     FxType::Flanger, FxType::Comp, FxType::Lofi, FxType::Spatial,
                                     FxType::DjEq, FxType::Comb };
}
