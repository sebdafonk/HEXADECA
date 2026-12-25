#include <decatrack/core/fx/FxKnobs.h>
#include <decatrack/core/render/SamplerProcessor.h>
#include <decatrack/core/seq/TrigParams.h>

#include "ParamApply.h"

namespace decatrack::render
{
    namespace
    {
        using model::ParamId;

        constexpr ParamId kEqParams[fx::kNumEqBands][2] = {
            { ParamId::EqLowFreq, ParamId::EqLowGain },
            { ParamId::EqMidFreq, ParamId::EqMidGain },
            { ParamId::EqHighFreq, ParamId::EqHighGain },
        };

        fx::FilterType filterType (float value) noexcept
        {
            const int type = static_cast<int> (value + 0.5f);
            return type > 0 && type < fx::kNumFilterTypes ? static_cast<fx::FilterType> (type) : fx::FilterType::Off;
        }
    }

    fx::TrackFxParams SamplerProcessor::fxParams (const model::TrackSound& sound, const model::Step& step) noexcept
    {
        const auto get = [&] (ParamId id) { return static_cast<double> (seq::lockedOrBase (step, sound, id)); };

        fx::TrackFxParams p;
        p.filter.type = filterType (seq::lockedOrBase (step, sound, ParamId::FilterType));
        p.filter.cutoffHz = get (ParamId::FilterFreq);
        p.filter.resonance = get (ParamId::FilterReso);
        p.filter.envDepth = get (ParamId::FilterEnvDepth);
        p.filter.envAttackMs = get (ParamId::FilterAttack);
        p.filter.envDecayMs = get (ParamId::FilterDecay);

        for (int b = 0; b < fx::kNumEqBands; ++b)
        {
            auto& band = p.eq.bands[static_cast<std::size_t> (b)];
            band.frequency = get (kEqParams[b][0]);
            band.gainDb = get (kEqParams[b][1]);
        }

        for (int s = 0; s < fx::kNumFxSlots; ++s)
        {
            auto& slot = p.slots[static_cast<std::size_t> (s)];
            slot.type = fx::fxTypeFromValue (get (model::fxTypeParam (s)));

            for (int k = 0; k < fx::kFxKnobs; ++k)
                slot.knobs[static_cast<std::size_t> (k)] = get (model::fxKnobParam (s, k));
        }

        p.freeze = get (ParamId::Freeze) >= 0.5;
        p.delaySend = get (ParamId::DelaySend);
        p.reverbSend = get (ParamId::ReverbSend);
        p.highCutHz = get (ParamId::FilterHighCut);
        return p;
    }

    bool detail::applyFxParam (fx::TrackFxParams& p, ParamId id, float value) noexcept
    {
        switch (id)
        {
            case ParamId::FilterType:     p.filter.type = filterType (value); return true;
            case ParamId::FilterFreq:     p.filter.cutoffHz = value; return true;
            case ParamId::FilterReso:     p.filter.resonance = value; return true;
            case ParamId::FilterEnvDepth: p.filter.envDepth = value; return true;
            case ParamId::Freeze:         p.freeze = value >= 0.5f; return true;
            case ParamId::DelaySend:      p.delaySend = value; return true;
            case ParamId::ReverbSend:     p.reverbSend = value; return true;
            case ParamId::FilterHighCut:  p.highCutHz = value; return true;
            default:                      break;
        }

        for (int b = 0; b < fx::kNumEqBands; ++b)
        {
            auto& band = p.eq.bands[static_cast<std::size_t> (b)];

            if (id == kEqParams[b][0]) { band.frequency = value; return true; }
            if (id == kEqParams[b][1]) { band.gainDb = value; return true; }
        }

        // Effets (module 2.6) : type et réglages, tous.
        const int s = model::fxSlotOf (id);

        if (s < 0)
            return false;

        auto& slot = p.slots[static_cast<std::size_t> (s)];
        const int knob = model::fxKnobOf (id);

        if (knob < 0)
            slot.type = fx::fxTypeFromValue (value);
        else
            slot.knobs[static_cast<std::size_t> (knob)] = value;

        return true;
    }

    std::optional<fx::TrackFxParams> SamplerProcessor::lockTrigFxParams (const fx::TrackFxParams& current,
                                                                         const model::Step& step) noexcept
    {
        auto p = current;
        bool changed = false;

        for (const auto& lock : step.locks)
            changed = detail::applyFxParam (p, lock.param, lock.value) || changed;

        return changed ? std::optional<fx::TrackFxParams> (p) : std::nullopt;
    }
}
