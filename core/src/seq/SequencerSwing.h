#pragma once

#include <decatrack/core/model/Project.h>

#include <cmath>
#include <cstdint>

namespace decatrack::seq
{
    // Retard de swing d'une piste à ce tick : les ticks impairs seulement.
    inline std::int64_t swingSamples (const model::Pattern& pattern, int track, std::int64_t tick, double samplesPerQuarter) noexcept
    {
        return (tick & 1) != 0 ? std::llround (pattern.swingDelayPpq (track) * samplesPerQuarter) : 0;
    }
}
