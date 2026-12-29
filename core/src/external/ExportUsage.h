#pragma once

// Interne à l'export : les valeurs qu'une piste d'une part prend (ExportPlan.cpp, ExportPlanLfo.cpp).

#include "ExportContext.h"

#include <algorithm>
#include <functional>

namespace decatrack::external
{
    // Valeurs prises par la piste : la part, les verrous des pas à trig et ceux des scènes.
    struct Usage
    {
        const model::Bank& bank;
        int partIndex;
        const model::Part& part;
        int track;

        void forEachStep (const std::function<void (const model::Step&)>& visit) const
        {
            for (const auto& pattern : bank.patterns)
                if (pattern->partIndex == partIndex)
                    for (const auto& step : pattern->tracks[static_cast<std::size_t> (track)].steps)
                        if (step.hasTrig())
                            visit (step);
        }

        bool any (model::ParamId id, const std::function<bool (float)>& test) const
        {
            if (test (part.track (track).param (id)))
                return true;

            bool found = false;
            forEachStep ([&] (const model::Step& step)
            {
                if (const auto* lock = step.findLock (id))
                    found = found || test (lock->value);
            });

            for (const auto& scene : part.scenes)
                if (const auto* lock = scene.find (track, id))
                    found = found || test (lock->value);

            return found;
        }

        float maximum (model::ParamId id) const
        {
            float best = part.track (track).param (id);
            any (id, [&best] (float v) { best = std::max (best, v); return false; });
            return best;
        }

        bool isPlayed() const
        {
            for (const auto& pattern : bank.patterns)
                if (pattern->partIndex == partIndex)
                    for (const auto& step : pattern->tracks[static_cast<std::size_t> (track)].steps)
                        if (step.isActive())
                            return true;

            for (const auto& scene : part.scenes)
                if (scene.usesTrack (track))
                    return true;

            return false;
        }
    };

    // Destinations des LFO (après les effets : elles y visent un réglage).
    void planLfos (const Usage& usage, TrackPlan& plan, SetExportReport& report);
}
