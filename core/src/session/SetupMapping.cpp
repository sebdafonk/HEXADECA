#include <decatrack/core/session/ControlMapping.h>
#include <decatrack/core/session/TransientSlices.h>

#include <cmath>
#include <cstdio>

// Encodeurs de la page SETUP qui règlent le sample du slot (SLCS, BPM, TRES) : position <-> valeur.
namespace decatrack::session
{
    namespace
    {
        std::string format (const char* pattern, double value)
        {
            char text[32] {};
            std::snprintf (text, sizeof (text), pattern, value);
            return text;
        }

        float clamp01 (float v) noexcept { return v >= 0.0f ? (v <= 1.0f ? v : 1.0f) : 0.0f; } // NaN -> 0
    }

    float setupToKnob (SetupKnob knob, const model::SampleSetup& setup) noexcept
    {
        if (knob == SetupKnob::Slices)
            return clamp01 (static_cast<float> (setup.slices) / static_cast<float> (model::kMaxSlices));

        if (knob == SetupKnob::Transients)
            return transientDbToKnob (setup.transientDb);

        if (knob == SetupKnob::Bpm && setup.bpm > 0.0f)
            return clamp01 ((setup.bpm - model::kMinSampleBpm) / (model::kMaxSampleBpm - model::kMinSampleBpm));

        return 0.0f;
    }

    model::SampleSetup knobToSetup (SetupKnob knob, float position, model::SampleSetup setup) noexcept
    {
        const float k = clamp01 (position);

        if (knob == SetupKnob::Bpm)
            setup.bpm = k <= 0.0f ? 0.0f
                                  : std::round ((model::kMinSampleBpm + k * (model::kMaxSampleBpm - model::kMinSampleBpm)) * 10.0f) / 10.0f;
        else if (knob == SetupKnob::Transients) // la détection elle-même : applyTransientSlices
            setup.transientDb = knobToTransientDb (k);
        else if (knob == SetupKnob::Slices) // grille régulière : remplace les slices libres
        {
            const auto attributes = setup;
            setup = model::makeSampleSetup (static_cast<int> (std::lround (k * static_cast<float> (model::kMaxSlices))), setup.bpm);
            model::copyAttributes (attributes, setup);
        }

        return model::normaliseSetup (setup);
    }

    std::string formatSetup (SetupKnob knob, const model::SampleSetup& setup)
    {
        if (knob == SetupKnob::Slices)
            return setup.slices == 0 ? std::string ("OFF") : std::to_string (setup.slices);

        if (knob == SetupKnob::Transients)
            return formatTransientDb (setup.transientDb);

        if (knob == SetupKnob::Bpm)
            return setup.bpm > 0.0f ? format ("%.1f", setup.bpm) : std::string ("--");

        return {};
    }
}
