#include <decatrack/core/seq/Sequencer.h>
#include <decatrack/core/seq/TrigParams.h>

#include "SequencerSwing.h"

#include <algorithm>
#include <climits>
#include <cmath>

// Programmation des trigs d'un pas de la grille (swing, micro-timing, changement de pattern en fin
// de suite) et file des trigs programmés ; déclenchement et bloc : Sequencer.cpp.
namespace decatrack::seq
{
    PatternSpan Sequencer::patternAt (const model::Project& project, double ppq, bool relocated) const noexcept
    {
        const bool fresh = relocated || needsSync;
        const auto list = ! fresh ? playing : (forcedId >= 0 ? Playlist::single (forcedId) : Playlist::from (project.selection));
        const std::int64_t anchor = fresh ? 0 : origin;
        // La marge absorbe une position d'hôte imprécise juste avant une frontière.
        const auto units = static_cast<std::int64_t> (std::floor (ppq * static_cast<double> (kUnitsPerQuarter) + 1.0e-3));
        const auto at = locate (list, project, units - anchor);
        const auto& pattern = patternOfId (project, at.patternId);
        const int length = patternUnits (pattern);

        return { at.patternId, at.entry,
                 static_cast<double> (anchor + at.entryUnit) / static_cast<double> (kUnitsPerQuarter),
                 static_cast<double> (length) / static_cast<double> (kUnitsPerQuarter) };
    }

    PatternSpan Sequencer::upcomingSpan (const model::Project& project, double ppq, bool relocated,
                                         double tolerance) const noexcept
    {
        // patternAt tolère une position d'hôte imprécise (un millième d'unité) : la nôtre est
        // précise, et cette marge ferait changer de tempo un échantillon trop tôt.
        constexpr double kHostMargin = 1.0e-3 / static_cast<double> (kUnitsPerQuarter);
        auto span = patternAt (project, ppq + tolerance - kHostMargin, relocated);

        if (relocated || needsSync || forcedId >= 0 || ppq - span.startQuarters > tolerance)
            return span;

        const auto target = Playlist::from (project.selection);

        if (target == playing)
            return span;

        const auto& first = patternOfId (project, target.at (0));
        const int units = patternUnits (first);
        return { target.at (0), 0, span.startQuarters, static_cast<double> (units) / static_cast<double> (kUnitsPerQuarter) };
    }

    // ---- File des trigs programmés ----------------------------------------------------------------

    void Sequencer::clearPending() noexcept
    {
        pendingCount = 0;
        patternChange = {};
        earlyUnit.fill (INT64_MIN);
    }

    void Sequencer::push (const PendingTrig& trig) noexcept
    {
        if (pendingCount >= kMaxPending) // ne peut pas arriver (au plus 3 par piste) : trig perdu
        {
            ++skipCount;
            return;
        }

        pending[static_cast<std::size_t> (pendingCount++)] = trig;
    }

    void Sequencer::pushStep (const model::Step& step, PendingTrig trig) noexcept
    {
        if (step.record)
        {
            trig.record = true;
            push (trig);
        }

        if (step.hasTrig())
        {
            trig.record = false;
            push (trig);
        }
    }

    void Sequencer::dropPending (int track, std::int64_t unit) noexcept
    {
        for (int i = pendingCount; --i >= 0;)
        {
            const auto& p = pending[static_cast<std::size_t> (i)];

            if (p.track == track && p.unit == unit)
                pending[static_cast<std::size_t> (i)] = pending[static_cast<std::size_t> (--pendingCount)];
        }
    }

    int Sequencer::nextPending (std::int64_t upTo) const noexcept
    {
        int next = -1;

        for (int i = 0; i < pendingCount; ++i)
        {
            const auto& p = pending[static_cast<std::size_t> (i)];

            if (p.offset > upTo)
                continue;

            if (next < 0)
            {
                next = i;
                continue;
            }

            const auto& best = pending[static_cast<std::size_t> (next)];

            // Au même instant : les enregistrements d'abord (un trig qui lit un recorder le trouve
            // relancé, quelle que soit sa piste).
            if (p.offset < best.offset || (p.offset == best.offset
                && (p.unit < best.unit || (p.unit == best.unit
                    && (p.record != best.record ? p.record : p.track < best.track)))))
                next = i;
        }

        return next;
    }

    // ---- Pas de la grille --------------------------------------------------------------------------

    // Trigs du pas (sauf ceux déjà programmés en avance) : grille + swing + micro-timing. Chaque piste a sa
    // grille (sa vitesse) : un instant qui ne tombe pas sur un de ses pas ne la concerne pas.
    void Sequencer::scheduleStep (const StepPosition& at, std::int64_t unit, int offset, const Context& context) noexcept
    {
        const auto& pattern = patternOfId (context.project, at.patternId);

        for (int track = 0; track < kNumTracks; ++track)
        {
            const auto t = static_cast<std::size_t> (track);
            std::int64_t tick = 0;

            if (! trackTickAt (at, pattern, track, tick))
                continue;

            lastTrackTick[t] = tick;

            if (earlyUnit[t] == unit)
            {
                earlyUnit[t] = INT64_MIN;

                if (earlyId[t] == at.patternId)
                    continue;

                dropPending (track, unit); // programmé pour un pattern qui ne vient finalement pas
            }

            const auto& step = pattern.step (track, stepOfTick (tick, pattern.trackLength (track)));

            if (! step.isActive())
                continue;

            const double samplesPerStep = context.samplesPerQuarter * pattern.trackStepPpq (track);
            const auto startTick = firstTickSince (playing, context.project, start, at.patternId,
                                                   stepUnits (pattern.trackScale (track)));
            const auto swing = swingSamples (pattern, track, tick, context.samplesPerQuarter);
            const auto micro = std::llround (step.microTiming * samplesPerStep / model::kMicroTimingDivisions);
            PendingTrig trig { std::max<std::int64_t> (offset, offset + swing + micro), unit, tick, startTick, track, at.patternId };
            // TRIG COUNT répartit ses départs entre le trig et le pas suivant de la piste.
            trig.span = std::llround (samplesPerStep) + swingSamples (pattern, track, tick + 1, context.samplesPerQuarter)
                        - (trig.offset - offset);

            if (trig.span <= 0) // trig parti après le pas suivant (swing et micro-timing) : un pas
                trig.span = std::llround (samplesPerStep);

            pushStep (step, trig);
        }
    }

    // Trigs en avance du pas suivant de chaque piste : programmés depuis son pas courant (offset = son
    // échantillon). Le pas suivant peut être le premier d'un autre pattern (chaîne ou changement demandé).
    void Sequencer::scheduleEarly (const StepPosition& at, std::int64_t unit, int offset, const Context& context) noexcept
    {
        const auto& current = patternOfId (context.project, at.patternId);

        for (int track = 0; track < kNumTracks; ++track)
        {
            std::int64_t currentTick = 0;

            if (! trackTickAt (at, current, track, currentTick))
                continue;

            const int currentUnits = stepUnits (current.trackScale (track));
            const std::int64_t nextUnit = unit + currentUnits;
            auto next = locate (playing, context.project, nextUnit - origin);
            std::int64_t nextInto = next.into;
            const bool replaced = next.entryStart && ! (context.target == playing);

            if (replaced) // la sélection en attente démarre à cette frontière
            {
                next = locate (context.target, context.project, 0);
                nextInto = 0;
            }

            const auto& pattern = patternOfId (context.project, next.patternId);
            const int nextUnits = stepUnits (pattern.trackScale (track));

            if (nextInto % nextUnits != 0)
                continue;

            const std::int64_t startTick = replaced ? 0 : firstTickSince (playing, context.project, start, next.patternId, nextUnits);
            const std::int64_t nextTick = next.passes * trackStepsPerPass (pattern, track) + nextInto / nextUnits;
            const auto& step = pattern.step (track, stepOfTick (nextTick, pattern.trackLength (track)));

            if (! step.isActive() || step.microTiming >= 0)
                continue;

            const double currentStep = context.samplesPerQuarter * current.trackStepPpq (track);
            const double nextStep = context.samplesPerQuarter * pattern.trackStepPpq (track);

            // Même vitesse : exactement (24 + micro) / 24 de pas après ce pas-ci.
            const double delay = (currentStep - nextStep)
                               + nextStep * (model::kMicroTimingDivisions + step.microTiming) / model::kMicroTimingDivisions;
            const auto swing = swingSamples (pattern, track, nextTick, context.samplesPerQuarter);
            PendingTrig trig { std::max<std::int64_t> (offset, offset + swing + std::llround (delay)), nextUnit, nextTick,
                               startTick, track, next.patternId };
            trig.span = std::llround (currentStep + nextStep)
                        + swingSamples (pattern, track, nextTick + 1, context.samplesPerQuarter) - (trig.offset - offset);
            pushStep (step, trig);
            earlyUnit[static_cast<std::size_t> (track)] = nextUnit;
            earlyId[static_cast<std::size_t> (track)] = next.patternId;
        }
    }

    // Une unité de la grille : changement de suite à la fin d'un pattern, puis le pas s'il en est un.
    void Sequencer::atUnit (std::int64_t unit, int offset, const Context& context) noexcept
    {
        auto at = locate (playing, context.project, unit - origin);
        const bool requested = ! (context.target == playing);
        bool boundary = at.entryStart;

        // Un pattern de longueur maîtresse infinie cède la place à un changement demandé à la fin de sa longueur.
        if (requested && ! boundary && at.onStep && at.into > 0)
        {
            const auto& current = patternOfId (context.project, at.patternId);
            boundary = current.infinite && current.chainAfter == 0
                       && at.into % (static_cast<std::int64_t> (std::max (current.length, 1)) * stepUnits (current.scale)) == 0;
        }

        if (boundary && requested)
        {
            playing = context.target;
            origin = unit;
            haveStart = false;
            pendingChange = false;
            at = locate (playing, context.project, 0);
        }

        // Un instant hors des pas du pattern ne sert qu'aux pistes qui ont leur propre vitesse.
        if (! at.onStep && ! hasOwnScale (patternOfId (context.project, at.patternId)))
            return;

        if (! haveStart)
        {
            start = at;
            haveStart = true;
        }

        if (at.onStep)
        {
            lastGridTick = at.tick;

            if (at.patternId != playingId)
                patternChange = { true, offset, unit, at.patternId };

            playingId = at.patternId;
            playingEntry = at.entry;
        }

        scheduleStep (at, unit, offset, context);
        scheduleEarly (at, unit, offset, context);
        firePending (offset, context);
    }
}
