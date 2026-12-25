#include <decatrack/core/seq/Playlist.h>

#include <algorithm>

namespace decatrack::seq
{
    namespace
    {
        std::int64_t floorDiv (std::int64_t value, std::int64_t divisor) noexcept
        {
            const auto q = value / divisor;
            return (value % divisor != 0 && value < 0) ? q - 1 : q;
        }

        // Nombre d'entrées de ce pattern avant le rang end.
        int countBefore (const Playlist& list, int patternId, int end) noexcept
        {
            int n = 0;

            for (int i = 0; i < end; ++i)
                n += list.at (i) == patternId ? 1 : 0;

            return n;
        }
    }

    int patternUnits (const model::Pattern& pattern) noexcept
    {
        return std::max (pattern.playSteps(), 1) * stepUnits (pattern.scale);
    }

    int stepUnits (model::PatternScale scale) noexcept
    {
        using S = model::PatternScale;

        switch (scale)
        {
            case S::OneEighth:     return 48;
            case S::OneQuarter:    return 24;
            case S::Half:          return 12;
            case S::ThreeQuarters: return 8;
            case S::ThreeHalves:   return 4;
            case S::Two:           return 3;
            case S::One:           break;
        }

        return 6;
    }

    Playlist Playlist::single (int patternId) noexcept
    {
        Playlist list;
        list.ids[0] = static_cast<std::uint16_t> (model::isValidPatternId (patternId) ? patternId : 0);
        return list;
    }

    Playlist Playlist::from (const model::PatternSelection& selection) noexcept
    {
        Playlist list;
        int n = 0;

        for (const int id : selection.chain)
            if (model::isValidPatternId (id) && n < model::kMaxChainLength)
                list.ids[static_cast<std::size_t> (n++)] = static_cast<std::uint16_t> (id);

        if (n == 0)
            return single (selection.pattern);

        list.count = n;
        return list;
    }

    bool Playlist::operator== (const Playlist& other) const noexcept
    {
        return count == other.count && std::equal (ids.begin(), ids.begin() + count, other.ids.begin());
    }

    const model::Pattern& patternOfId (const model::Project& project, int patternId) noexcept
    {
        const int id = model::isValidPatternId (patternId) ? patternId : 0;
        return project.banks[static_cast<std::size_t> (model::bankOfId (id))]
            .patterns[static_cast<std::size_t> (model::patternOfId (id))].get();
    }

    StepPosition locate (const Playlist& list, const model::Project& project, std::int64_t units) noexcept
    {
        std::int64_t total = 0;

        for (int i = 0; i < list.count; ++i)
            total += patternUnits (patternOfId (project, list.at (i)));

        StepPosition position;
        position.cycle = floorDiv (units, total);
        std::int64_t into = units - position.cycle * total;

        for (int i = 0; i < list.count; ++i)
        {
            const auto duration = patternUnits (patternOfId (project, list.at (i)));
            position.entry = i;

            if (into < duration)
                break;

            into -= duration;
        }

        position.entryUnit = units - into;
        position.patternId = list.at (position.entry);
        const auto& pattern = patternOfId (project, position.patternId);
        const int step = stepUnits (pattern.scale);
        const int length = std::max (pattern.playSteps(), 1);
        const int occurrences = countBefore (list, position.patternId, list.count);
        const int ordinal = countBefore (list, position.patternId, position.entry);

        position.local = static_cast<int> (into / step);
        position.passes = position.cycle * occurrences + ordinal;
        position.into = into;
        position.tick = position.passes * length + position.local;
        position.onStep = into % step == 0;
        position.entryStart = into == 0;
        return position;
    }

    std::int64_t firstTickSince (const Playlist& list, const model::Project& project,
                                 const StepPosition& start, int patternId, int stepUnitsOfTrack) noexcept
    {
        const auto& pattern = patternOfId (project, patternId);
        const int width = stepUnitsOfTrack > 0 ? stepUnitsOfTrack : stepUnits (pattern.scale);
        const std::int64_t length = (patternUnits (pattern) + width - 1) / width; // pas par passage
        const int occurrences = countBefore (list, patternId, list.count);

        for (int i = start.entry; i < list.count; ++i)
        {
            if (list.at (i) != patternId)
                continue;

            const auto passes = start.cycle * occurrences + countBefore (list, patternId, i);
            return passes * length + (i == start.entry ? start.into / width : 0);
        }

        return (start.cycle + 1) * occurrences * length; // plus tard dans le cycle suivant
    }

    std::int64_t trackStepsPerPass (const model::Pattern& pattern, int track) noexcept
    {
        const int width = stepUnits (pattern.trackScale (track));
        return (patternUnits (pattern) + width - 1) / width;
    }

    bool trackTickAt (const StepPosition& at, const model::Pattern& pattern, int track, std::int64_t& tick) noexcept
    {
        const int width = stepUnits (pattern.trackScale (track));

        if (at.into % width != 0)
            return false;

        tick = at.passes * trackStepsPerPass (pattern, track) + at.into / width;
        return true;
    }
}
