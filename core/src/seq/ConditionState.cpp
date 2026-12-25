#include <decatrack/core/seq/ConditionState.h>

namespace decatrack::seq
{
    namespace
    {
        // splitmix64 : mélange entier déterministe (aucune bibliothèque C, même résultat partout).
        std::uint64_t mix (std::uint64_t x) noexcept
        {
            x += 0x9E3779B97F4A7C15ull;
            x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
            x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
            return x ^ (x >> 31);
        }
    }

    int ConditionState::randomPercent (int track, std::int64_t tick) noexcept
    {
        const auto key = static_cast<std::uint64_t> (tick) * 0x100000001B3ull + static_cast<std::uint64_t> (track + 1);
        return static_cast<int> (mix (mix (key)) % 100u);
    }

    std::int64_t ConditionState::iteration (std::int64_t tick, int trackLength) noexcept
    {
        const std::int64_t n = trackLength > 0 ? trackLength : 1;
        const auto q = tick / n;
        return (tick % n != 0 && tick < 0) ? q - 1 : q;
    }

    bool ConditionState::evaluate (model::TrigCondition condition, int track, std::int64_t tick, int trackLength,
                                   std::int64_t startTick, bool commit) noexcept
    {
        using T = model::ConditionType;

        if (track < 0 || track >= kNumTracks)
            return false;

        auto& last = lastResult[static_cast<std::size_t> (track)];
        const bool neighbor = track > 0 && lastResult[static_cast<std::size_t> (track - 1)];
        const bool first = iteration (tick, trackLength) == iteration (startTick, trackLength);

        bool result = true;
        bool remember = true;

        switch (condition.type)
        {
            case T::None:        result = true; remember = false; break;
            case T::Fill:        result = fill; break;
            case T::NotFill:     result = ! fill; break;
            case T::Pre:         result = last; remember = false; break;
            case T::NotPre:      result = ! last; remember = false; break;
            case T::Neighbor:    result = neighbor; remember = false; break;
            case T::NotNeighbor: result = ! neighbor; remember = false; break;
            case T::First:       result = first; break;
            case T::NotFirst:    result = ! first; break;
            case T::Probability: result = randomPercent (track, tick) < condition.a; break;

            case T::Ratio:
            {
                const std::int64_t b = condition.b > 0 ? condition.b : 1;
                const auto n = iteration (tick, trackLength);
                result = ((n % b) + b) % b == condition.a - 1;
                break;
            }
        }

        if (remember && commit)
            last = result;

        return result;
    }
}
