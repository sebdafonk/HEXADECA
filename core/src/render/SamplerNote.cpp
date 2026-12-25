#include <decatrack/core/render/SamplerProcessor.h>
#include <decatrack/core/seq/TrigParams.h>

#include "ParamApply.h"

#include <algorithm>
#include <cmath>

// Réglages d'une note de sample : au départ (part + p-locks), et après un trig Lock.
namespace decatrack::render
{
    voice::NoteParams SamplerProcessor::noteParams (const model::TrackSound& sound, const model::Step& step,
                                                    double samplesPerStep, const model::SampleSetup& setup,
                                                    double tempo) noexcept
    {
        using model::ParamId;
        const auto get = [&] (ParamId id) { return seq::lockedOrBase (step, sound, id); };

        voice::NoteParams p;
        p.pitch = get (ParamId::Pitch);
        p.start = get (ParamId::Start);
        p.length = get (ParamId::Length);
        p.volume = get (ParamId::Volume);
        p.pan = get (ParamId::Pan);
        p.attackMs = get (ParamId::Attack);
        p.decayMs = get (ParamId::Decay);
        p.sustain = get (ParamId::Sustain);
        p.releaseMs = get (ParamId::Release);
        p.gateSamples = seq::gateSamples (step, sound, samplesPerStep);

        if (const int slice = model::sliceIndex (setup, get (ParamId::Slice)); slice >= 0)
        {
            p.sliceCount = setup.slices;
            p.slice = slice;
            const int wanted = std::max (1, static_cast<int> (std::lround (get (ParamId::SliceCount))));
            const int last = std::min (slice + wanted, setup.slices) - 1;
            p.sliceSpan = std::max (1, last - slice + 1);

            if (! setup.points.empty())
            {
                const auto& zone = setup.points[static_cast<std::size_t> (slice)];
                p.sliceStart = zone.start;
                p.sliceEnd = zone.end;

                // Plusieurs slices : un bloc continu jusqu'à la fin la plus lointaine ; gain, envers
                // et point de boucle sont ceux de la première.
                for (int i = slice + 1; i <= last && i < static_cast<int> (setup.points.size()); ++i)
                    p.sliceEnd = std::max (p.sliceEnd, setup.points[static_cast<std::size_t> (i)].end);

                p.sliceLoop = zone.loop;
                p.sliceGain = zone.gain;
                p.reverse = zone.reverse;
            }
        }

        // Boucle et stretch de la piste : 2 / 3 = AUTO, ce que le sample demande (éditeur de sample).
        const float loopParam = get (ParamId::Loop);
        p.loop = loopParam >= 1.5f ? setup.loopMode != model::LoopMode::Off : loopParam >= 0.5f;
        p.pingPong = loopParam >= 1.5f && setup.loopMode == model::LoopMode::PingPong;
        p.loopPoint = setup.loopPoint;
        p.trimStart = setup.trimStart;
        p.trimEnd = setup.trimEnd;
        p.sampleGain = setup.gainDb == 0.0f ? 1.0f
                                            : static_cast<float> (voice::semitoneRatio (static_cast<double> (setup.gainDb) * (12.0 / 6.020599913279624)));

        const float stretchParam = get (ParamId::Stretch);
        const auto stretchMode = stretchParam >= 2.5f ? setup.stretchMode
                                 : stretchParam >= 1.5f ? model::StretchMode::Beat
                                 : stretchParam >= 0.5f ? model::StretchMode::Normal : model::StretchMode::Off;
        p.stretch = stretchMode != model::StretchMode::Off;
        p.beat = stretchMode == model::StretchMode::Beat;
        // RATE : valeur signée (0 = silence, négatif = à l'envers). RateMode PTCH : la hauteur suit (avec le
        // time-stretch de la piste, la durée reste calée sur le tempo) ; TIME : la durée seule, par le
        // time-stretch (même si TSTR est coupé, sauf à x1).
        const double rateValue = get (ParamId::Rate);
        const double magnitude = std::abs (rateValue);
        const bool timeMode = get (ParamId::RateMode) >= 0.5f;
        const bool trackStretch = p.stretch;
        const double sync = trackStretch && setup.bpm > 0.0f && tempo > 0.0 ? tempo / static_cast<double> (setup.bpm) : 1.0;

        p.rateReverse = rateValue < 0.0;
        p.stretch = trackStretch || (timeMode && magnitude != 1.0);

        if (! p.stretch)
        {
            p.rate = magnitude;
        }
        else if (timeMode)
        {
            p.rate = magnitude * sync;
        }
        else
        {
            p.rate = sync;
            p.pitchRate = std::clamp (magnitude, voice::kMinRate, voice::kMaxRate);
            p.rateIsPitch = true;
        }

        p.rate = magnitude > 0.0 ? std::clamp (p.rate, voice::kMinRate, voice::kMaxRate) : 0.0;
        return p;
    }

    bool detail::applyLiveParam (voice::LiveParams& live, model::ParamId id, float value) noexcept
    {
        switch (id)
        {
            case model::ParamId::Pitch:  live.pitch = value; return true;
            case model::ParamId::Volume: live.volume = value; return true;
            case model::ParamId::Pan:    live.pan = value; return true;
            default:                     return false;
        }
    }

    std::optional<voice::LiveParams> SamplerProcessor::lockTrigParams (const voice::LiveParams& current,
                                                                      const model::Step& step) noexcept
    {
        auto live = current;
        bool changed = false;

        for (const auto& lock : step.locks)
            changed = detail::applyLiveParam (live, lock.param, lock.value) || changed;

        return changed ? std::optional<voice::LiveParams> (live) : std::nullopt;
    }
}
