#include <decatrack/core/seq/Sequencer.h>
#include <decatrack/core/seq/TrigParams.h>

#include "SequencerSwing.h"

#include <algorithm>
#include <climits>
#include <cmath>

// Ce qui suit le trig d'un pas : reprises (retrig et TRIG COUNT) et slide.
//
// TRIG COUNT (module 2a) : le trig part TrigCount fois en tout, à intervalles égaux entre lui et le pas
// suivant de la piste. Chaque départ est un trig complet, avec son propre retrig ; le suivant coupe ce
// retrig. Les instants sont comptés depuis le premier départ, sans dérive.
namespace decatrack::seq
{
    void Sequencer::dropRepeats (int track, bool counted) noexcept
    {
        for (int i = pendingCount; --i >= 0;)
        {
            const auto& p = pending[static_cast<std::size_t> (i)];

            if (p.track == track && (p.repeat > 0 || (counted && p.countRepeat > 0)))
                pending[static_cast<std::size_t> (i)] = pending[static_cast<std::size_t> (--pendingCount)];
        }
    }

    // La reprise suivante du retrig, s'il en reste. À égalité avec un trig du pas ou un départ de
    // TRIG COUNT, celui-ci passe devant et coupe la reprise.
    void Sequencer::scheduleRetrig (const PendingTrig& trig, const model::Step& step, const model::TrackSound& sound,
                                    double samplesPerStep) noexcept
    {
        const auto count = std::lround (lockedOrBase (step, sound, model::ParamId::RetrigCount));

        if (trig.repeat >= count)
            return;

        const double interval = std::max (1.0, static_cast<double> (lockedOrBase (step, sound, model::ParamId::RetrigTime))
                                                   * samplesPerStep);
        auto next = trig;
        next.repeat = trig.repeat + 1;
        next.unit = INT64_MAX;
        const auto delta = std::llround (next.repeat * interval) - std::llround (trig.repeat * interval);
        next.offset += delta;
        next.since += delta;
        push (next);
    }

    // Le départ suivant de TRIG COUNT, s'il en reste (appelé avec un départ, pas avec un retrig).
    void Sequencer::scheduleCount (const PendingTrig& trig, const model::Step& step, const model::TrackSound& sound) noexcept
    {
        const auto count = std::lround (lockedOrBase (step, sound, model::ParamId::TrigCount));

        if (trig.countRepeat + 1 >= count)
            return;

        const double interval = std::max (1.0, static_cast<double> (trig.span) / static_cast<double> (count));
        auto next = trig;
        next.countRepeat = trig.countRepeat + 1;
        next.unit = INT64_MAX - 1; // après les trigs de la grille, avant les retrigs
        const auto delta = std::llround (next.countRepeat * interval) - std::llround (trig.countRepeat * interval);
        next.offset += delta;
        next.since += delta;
        push (next);
    }

    void Sequencer::findSlide (TrigEvent& event, const model::Pattern& pattern, const PendingTrig& trig,
                               double samplesPerQuarter) noexcept
    {
        const int track = trig.track;
        const int length = pattern.trackLength (track);
        const double samplesPerStep = samplesPerQuarter * pattern.trackStepPpq (track);

        for (int distance = 1; distance <= length; ++distance)
        {
            const auto& next = pattern.step (track, (event.stepIndex + distance) % length);

            if (! next.hasTrig() || next.isOneShot()) // one-shot : peut ne pas jouer, pas une cible de slide
                continue;

            const auto micro = (next.microTiming - event.step->microTiming) * samplesPerStep / model::kMicroTimingDivisions;
            const auto swing = swingSamples (pattern, track, trig.tick + distance, samplesPerQuarter)
                               - swingSamples (pattern, track, trig.tick, samplesPerQuarter);
            event.slideTo = &next;
            event.slideSamples = std::max<std::int64_t> (1, std::llround (distance * samplesPerStep + micro) + swing);
            return;
        }
    }
}
