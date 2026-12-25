#include <decatrack/core/render/SamplerProcessor.h>
#include <decatrack/core/seq/TrigParams.h>

#include "ParamApply.h"

#include <algorithm>

// Scènes et crossfader du moteur (module 2.7).
namespace decatrack::render
{
    float SamplerProcessor::CrossfadeRamp::at (std::int64_t sample) const noexcept
    {
        if (sample >= start + length)
            return to;

        const auto done = std::max<std::int64_t> (0, sample - start);
        return from + (to - from) * (static_cast<float> (done) / static_cast<float> (length));
    }

    void SamplerProcessor::prepareScenes() noexcept
    {
        scenes = {};
        crossfade = {};
        crossfadeSnaps = true;
        scenesPending = false;
        sceneProject = nullptr;
    }

    void SamplerProcessor::beginSceneBlock() noexcept
    {
        const float wanted = crossfader.load (std::memory_order_relaxed);
        const float target = wanted >= 0.0f ? std::min (wanted, 1.0f) : 0.0f; // NaN : 0

        if (crossfadeSnaps)
        {
            crossfade = { target, target, blockClock, 0 };
            crossfadeSnaps = false;
        }
        else if (target != crossfade.to)
        {
            const auto length = static_cast<std::int64_t> (kCrossfadeSeconds * sampleRate);
            crossfade = { crossfade.at (blockClock), target, blockClock, std::max<std::int64_t> (1, length) };
            scenesPending = true;
        }

        // Un nouveau projet publié (scènes, part, côtés coupés) : les notes en cours le suivent. Le
        // précédent reste vivant tant que celui-ci n'est pas acquis : la comparaison est sûre.
        if (project != sceneProject)
        {
            sceneProject = project;
            scenesPending = true;
            machinesDirty = true;
        }
    }

    void SamplerProcessor::Listener::shapeSound (int offset, int track, const model::Part& part,
                                                 model::TrackSound& sound) noexcept
    {
        const auto sides = model::activeScenes (part, processor.project->sceneMute);
        model::morphSound (sides, track, processor.crossfade.at (processor.blockClock + offset), sound);

        // Piste master : aucun sample, ses trigs ne règlent que le traitement du mix.
        if (processor.project->isMaster (track))
            sound.machine = model::MachineType::Neighbor;
    }

    // Une note démarre : ses p-locks, et les réglages que les scènes lui ont donnés (event.sound).
    void SamplerProcessor::noteScenes (const seq::TrigEvent& event) noexcept
    {
        auto& state = scenes[static_cast<std::size_t> (event.track)];
        state.hasNote = true;
        state.bank = model::bankOfId (event.patternId);
        state.part = project->pattern (state.bank, model::patternOfId (event.patternId)).partIndex;
        state.stepLocked.reset();
        lockScenes (event);

        state.applied = model::sceneParams (model::activeScenes (*event.part, project->sceneMute), event.track);

        for (int p = 0; p < model::kNumTrackParams; ++p)
            if (state.applied.test (static_cast<std::size_t> (p)))
                state.appliedValue[static_cast<std::size_t> (p)] =
                    seq::lockedOrBase (*event.step, *event.sound, static_cast<model::ParamId> (p));
    }

    // Les p-locks d'un trig passent avant les scènes, jusqu'à la note suivante.
    void SamplerProcessor::lockScenes (const seq::TrigEvent& event) noexcept
    {
        auto& state = scenes[static_cast<std::size_t> (event.track)];

        for (const auto& lock : event.step->locks)
        {
            const auto p = static_cast<std::size_t> (model::paramIndex (lock.param));
            state.stepLocked.set (p);
            state.stepValue[p] = lock.value;

            if (state.applied.test (p))
                state.appliedValue[p] = lock.value;
        }
    }

    void SamplerProcessor::updateScenes (std::int64_t sample) noexcept
    {
        const float position = crossfade.at (sample);

        for (int t = 0; t < kNumTracks; ++t)
            if (scenes[static_cast<std::size_t> (t)].hasNote)
                updateTrackScenes (t, position, sample);

        scenesPending = sample < crossfade.start + crossfade.length; // rampe en cours : on revient
    }

    // Applique à la note en cours les réglages que les scènes changent (ou rendent à la part).
    void SamplerProcessor::updateTrackScenes (int track, float position, std::int64_t sample) noexcept
    {
        const auto t = static_cast<std::size_t> (track);
        auto& state = scenes[t];
        const auto& part = project->part (state.bank, state.part);
        const auto sides = model::activeScenes (part, project->sceneMute);
        const auto wanted = model::sceneParams (sides, track);
        const auto touched = wanted | state.applied;

        if (touched.none())
            return;

        const auto& base = part.track (track);
        const auto* playing = voices[t].playingVoice();
        auto live = playing != nullptr ? playing->liveParams() : voice::LiveParams {};
        auto effectParams = effects[t].params();
        auto lfoSettings = lfos[t].params();
        bool liveChanged = false, effectChanged = false, lfoChanged = false;

        for (int p = 0; p < model::kNumTrackParams; ++p)
        {
            const auto i = static_cast<std::size_t> (p);

            if (! touched.test (i))
                continue;

            const auto id = static_cast<model::ParamId> (p);
            const float value = state.stepLocked.test (i) ? state.stepValue[i]
                                                          : model::morphedParam (base, sides, track, id, position);

            if (state.applied.test (i) && state.appliedValue[i] == value)
                continue;

            state.appliedValue[i] = value;
            liveChanged = detail::applyLiveParam (live, id, value) || liveChanged;
            effectChanged = detail::applyFxParam (effectParams, id, value) || effectChanged;
            lfoChanged = detail::applyLfoParam (lfoSettings, id, value) || lfoChanged;
        }

        state.applied = wanted;

        if (liveChanged && playing != nullptr)
            voices[t].applyLive (live);

        if (effectChanged)
            effects[t].set (effectParams, false);

        if (lfoChanged)
        {
            const auto now = lfoTime (sample);
            lfos[t].set (lfoSettings, now);

            if (lfos[t].isActive() || modulated[t])
                applyModulation (track, lfos[t].offsets (now), kControlInterval);
        }
    }
}
