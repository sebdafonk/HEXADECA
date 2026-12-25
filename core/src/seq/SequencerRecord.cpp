#include <decatrack/core/seq/Sequencer.h>

#include <algorithm>
#include <cmath>
#include <limits>

// Enregistrement des notes : de quel pas un instant est-il le plus proche ?
namespace decatrack::seq
{
    NearestStep Sequencer::nearestStep (const model::Project& project, int track, double ppq) const noexcept
    {
        const double now = ppq * static_cast<double> (kUnitsPerQuarter) - static_cast<double> (origin);
        const auto nowUnit = static_cast<std::int64_t> (std::floor (now));
        const auto current = locate (playing, project, nowUnit);
        const int width = stepUnits (patternOfId (project, current.patternId).trackScale (track)); // vitesse de la piste
        const std::int64_t base = current.entryUnit + (current.into / width) * width;
        const auto target = forcedId >= 0 ? Playlist::single (forcedId) : Playlist::from (project.selection);

        NearestStep best;
        double bestDistance = std::numeric_limits<double>::max();

        // Le pas précédent, le pas en cours et le suivant : avec le swing, le plus proche est l'un d'eux.
        for (int k = -1; k <= 1; ++k)
        {
            const std::int64_t unit = base + k * width;
            auto at = locate (playing, project, unit);
            std::int64_t stepUnit = 0;
            const int unitsHere = stepUnits (patternOfId (project, at.patternId).trackScale (track));

            if (at.entryStart && unit > nowUnit && ! (target == playing))
            {
                at = locate (target, project, 0); // la sélection en attente démarre à cette frontière
                stepUnit = unit;
            }
            else
            {
                stepUnit = at.entryUnit + (at.into / unitsHere) * unitsHere;
            }

            const auto& pattern = patternOfId (project, at.patternId);
            const int stepWidth = stepUnits (pattern.trackScale (track));
            const std::int64_t tick = at.passes * trackStepsPerPass (pattern, track) + at.into / stepWidth;
            const double swing = (tick & 1) != 0 ? pattern.swingDelayPpq (track) * static_cast<double> (kUnitsPerQuarter) : 0.0;
            const double distance = std::abs (now - (static_cast<double> (stepUnit) + swing));

            if (distance < bestDistance)
            {
                bestDistance = distance;
                const auto micro = std::lround ((now - (static_cast<double> (stepUnit) + swing))
                                                / stepWidth * model::kMicroTimingDivisions);
                best = { at.patternId, tick, stepOfTick (tick, pattern.trackLength (track)),
                         static_cast<int> (std::clamp<long> (micro, model::kMinMicroTiming, model::kMaxMicroTiming)) };
            }
        }

        return best;
    }
}
