#include <decatrack/core/render/SamplerProcessor.h>
#include <decatrack/core/mix/MixTargets.h>
#include <decatrack/core/seq/TrigParams.h>

#include <algorithm>

// Machines sans sample du moteur (module 2.10) : Thru, Neighbor, Pickup. Leurs réglages (part,
// scènes, p-locks du dernier trig) agissent sans attendre de note ; signaux : live::LiveRack.
namespace decatrack::render
{
    namespace
    {
        using model::ParamId;

        std::uint32_t bit (int track) noexcept { return std::uint32_t { 1 } << track; }

        // Aucun p-lock. Construit au chargement : un vecteur vide alloue en Debug sous MSVC.
        const model::Step kNoStep {};

        bool hasSampleTrig (const model::Pattern& pattern, int track) noexcept
        {
            const int length = pattern.trackLength (track);

            for (int s = 0; s < length; ++s)
                if (pattern.step (track, s).trig == model::TrigType::Sample)
                    return true;

            return false;
        }

        template <typename Enum>
        Enum choice (float value, int count) noexcept
        {
            return static_cast<Enum> (std::clamp (static_cast<int> (value + 0.5f), 0, count - 1));
        }
    }

    void SamplerProcessor::reserveLoopers (const model::Project& projectToPrepare)
    {
        rack.reserveLoopers (live::pickupTracks (projectToPrepare));
        recorders.reserve (live::recorderTracks (projectToPrepare));
    }

    void SamplerProcessor::prepareLive() noexcept
    {
        livePattern = -1;
        liveMask = chainedMask = 0;
        machinesSnap = true;
        machinesDirty = false;
        liveTrigPattern.fill (-1);
        liveContinuous.fill (true);
    }

    // Position musicale vue par les loopers ; le pattern en cours est celui de l'échantillon sample.
    live::LoopClock SamplerProcessor::loopClock (std::int64_t sample, bool relocated) const noexcept
    {
        live::LoopClock clock;
        clock.sample = blockClock;
        clock.playing = ppqMoving;
        clock.anchorPpq = anchorPpq;
        clock.anchorSample = anchorSample;
        clock.samplesPerQuarter = samplesPerQuarter;

        if (project != nullptr)
        {
            const auto span = sequencer.patternAt (*project, clock.ppq (sample), relocated);
            clock.patternStartQuarters = span.startQuarters;
            clock.patternQuarters = span.quarters;
        }

        return clock;
    }

    void SamplerProcessor::beginLiveBlock (const Transport& transport) noexcept
    {
        const bool stopped = transport.justStopped();
        const bool moved = transport.justStarted() || transport.jumped();

        if (stopped) // les p-locks d'un trig ne survivent pas à l'arrêt : retour à la part
        {
            for (int t = 0; t < kNumTracks; ++t)
                if ((liveMask & bit (t)) != 0)
                    scenes[static_cast<std::size_t> (t)].stepLocked.reset();

            liveTrigPattern.fill (-1);
            machinesDirty = true;
        }

        liveRelocated = stopped || moved || livePattern < 0;

        if (livePattern < 0) // premier bloc : le pattern que le séquenceur va jouer
        {
            const double ppq = ppqMoving ? anchorPpq : 0.0;
            livePattern = sequencer.patternAt (*project, ppq, true).patternId;
            machinesDirty = true;
        }

        rack.beginBlock (loopClock (blockClock, liveRelocated), moved, stopped);
    }

    // Machines, sens de la porte et routage de la chaîne d'après le pattern en cours.
    void SamplerProcessor::configureMachines() noexcept
    {
        const int bank = model::bankOfId (livePattern);
        const auto& pattern = seq::patternOfId (*project, livePattern);
        const auto& part = project->part (bank, pattern.partIndex);
        const std::int64_t now = blockClock + listener.position;
        const auto wasLive = liveMask;
        liveMask = chainedMask = 0;

        for (int t = 0; t < kNumTracks; ++t)
        {
            const auto i = static_cast<std::size_t> (t);
            const bool master = project->isMaster (t);
            // Piste master : la source en direct reste muette, son entrée est le mix (renderSegment).
            const auto machine = master ? model::MachineType::Flex : part.track (t).machine;
            liveContinuous[i] = ! hasSampleTrig (pattern, t);
            rack.setMachine (t, machine, liveContinuous[i], machinesSnap);

            if (! model::isLiveMachine (machine) && ! master)
                continue;

            liveMask |= bit (t);

            if (machine == model::MachineType::Neighbor && t > 0)
                chainedMask |= bit (t);

            // Piste qui jouait des notes : ses p-locks de note ne la suivent pas.
            if ((wasLive & bit (t)) == 0 && liveTrigPattern[i] != livePattern)
                scenes[i].stepLocked.reset();

            scenes[i].hasNote = false; // les réglages de la piste suivent la part, plus la note
            scenes[i].bank = bank;
            scenes[i].part = pattern.partIndex;
            updateLiveTrack (t, now);
        }

        configureMidi (part, bank, pattern.partIndex, now);
        machinesSnap = false;
        machinesDirty = false;
        mixer.setTargets (mix::computeMixTargets (*project, activeOutputs.load (std::memory_order_relaxed), chainedMask));
    }

    void SamplerProcessor::changePattern (int patternId) noexcept
    {
        if (patternId == livePattern)
            return;

        livePattern = patternId;

        for (int t = 0; t < kNumTracks; ++t) // p-locks d'un autre pattern oubliés (sauf trig en avance)
            if ((liveMask & bit (t)) != 0 && liveTrigPattern[static_cast<std::size_t> (t)] != patternId)
                scenes[static_cast<std::size_t> (t)].stepLocked.reset();

        configureMachines();
    }

    // Son d'une piste sans note : part, scènes à la position du crossfader, puis p-locks en vigueur.
    void SamplerProcessor::updateLiveTrack (int track, std::int64_t sample) noexcept
    {
        const auto t = static_cast<std::size_t> (track);
        const auto& state = scenes[t];
        const auto& part = project->part (state.bank, state.part);
        auto sound = part.track (track);
        model::morphSound (model::activeScenes (part, project->sceneMute), track, crossfade.at (sample), sound);

        for (int p = 0; p < model::kNumTrackParams; ++p)
            if (state.stepLocked.test (static_cast<std::size_t> (p)))
                sound.params[static_cast<std::size_t> (p)] = state.stepValue[static_cast<std::size_t> (p)];

        applyLiveSound (track, sound, kNoStep, sample, false);
    }

    void SamplerProcessor::updateLive (std::int64_t sample) noexcept
    {
        for (int t = 0; t < kNumTracks; ++t)
            if ((liveMask & bit (t)) != 0)
                updateLiveTrack (t, sample);
    }

    void SamplerProcessor::applyLiveSound (int track, const model::TrackSound& sound, const model::Step& step,
                                           std::int64_t sample, bool startEnvelope) noexcept
    {
        const auto t = static_cast<std::size_t> (track);
        const auto get = [&] (ParamId id) { return seq::lockedOrBase (step, sound, id); };

        live::LooperSettings settings;
        // Le Pickup suit les réglages d'enregistrement de la piste (REC1 / REC2).
        const double stepQuarters = seq::patternOfId (*project, livePattern).stepPpq();
        const auto steps = [&] (ParamId id) { return static_cast<double> (static_cast<int> (get (id) + 0.5f)); };
        const auto frames = [&] (ParamId id) { return std::llround (steps (id) * stepQuarters * samplesPerQuarter); };
        settings.quantize = choice<model::LoopQuantize> (get (ParamId::RecQuant), model::kNumLoopQuantizes);
        settings.monitor = choice<model::MonitorMode> (get (ParamId::LoopMonitor), model::kNumMonitorModes);
        settings.input = choice<model::InputSource> (get (ParamId::RecSource), model::kNumRecInputSources);
        settings.feedback = get (ParamId::LoopFeedback);
        settings.mode = choice<model::RecTrigMode> (get (ParamId::RecTrig), model::kNumRecTrigModes);
        settings.lengthQuarters = steps (ParamId::RecLength) * stepQuarters;
        settings.fadeInFrames = frames (ParamId::RecFadeIn);
        settings.fadeOutFrames = frames (ParamId::RecFadeOut);
        settings.monitorLevel = get (ParamId::LoopMonitorLevel);
        settings.playQuantize = choice<model::LoopQuantize> (get (ParamId::LoopPlayQuant), model::kNumLoopQuantizes);
        settings.direction = choice<model::LoopDirectionMode> (get (ParamId::LoopDirection), model::kNumLoopDirections);
        settings.pitchRatio = voice::semitoneRatio (std::clamp (std::floor (static_cast<double> (get (ParamId::Pitch)) + 0.5), -12.0, 12.0));
        settings.gainOnly = get (ParamId::LoopOp) >= 0.5f;
        settings.lengthShift = static_cast<int> (steps (ParamId::LoopLength));
        rack.looper (track).setSettings (settings);
        rack.track (track).setSelection (choice<model::InputSource> (get (ParamId::InSource), model::kNumInputSources));
        rack.track (track).setInputMix (get (ParamId::InGain),
                                        choice<model::InputSource> (get (ParamId::InSource2), model::kNumInputSources),
                                        get (ParamId::InGain2));

        effects[t].set (fxParams (sound, step), startEnvelope);
        const auto now = lfoTime (sample);

        if (! startEnvelope) // au départ d'un trig, triggerLfos les a déjà réglés
            lfos[t].set (lfoParams (sound, step), now);

        rack.track (track).setLevels (get (ParamId::Volume), get (ParamId::Pan));

        if (lfos[t].isActive() || modulated[t])
            applyModulation (track, lfos[t].offsets (now), startEnvelope ? 0 : kControlInterval);
    }

    // Trig Sample d'une piste sans note : p-locks pris jusqu'au trig suivant, enveloppe du filtre et
    // LFO relancés ; Thru : la porte s'ouvre (ADSR, Gate).
    void SamplerProcessor::triggerLive (const seq::TrigEvent& event) noexcept
    {
        const auto t = static_cast<std::size_t> (event.track);
        auto& state = scenes[t];
        state.hasNote = false;
        state.bank = model::bankOfId (event.patternId);
        state.part = project->pattern (state.bank, model::patternOfId (event.patternId)).partIndex;
        state.stepLocked.reset();
        storeLocks (event);
        liveTrigPattern[t] = event.patternId;

        auto params = noteParams (*event.sound, *event.step, event.samplesPerStep);
        triggerLfos (event, params);
        applyLiveSound (event.track, *event.sound, *event.step, blockClock + event.offset, true);

        if (event.sound->machine == model::MachineType::Thru)
        {
            voice::AdsrEnvelope::Settings envelope;
            envelope.attackSamples = voice::msToSamples (params.attackMs, sampleRate);
            envelope.decaySamples = voice::msToSamples (params.decayMs, sampleRate);
            envelope.sustain = params.sustain;
            envelope.releaseSamples = voice::msToSamples (params.releaseMs, sampleRate);
            rack.track (event.track).trigger (envelope, event.gateSamples);
        }
    }

    void SamplerProcessor::storeLocks (const seq::TrigEvent& event) noexcept
    {
        auto& state = scenes[static_cast<std::size_t> (event.track)];

        for (const auto& lock : event.step->locks)
        {
            const auto p = static_cast<std::size_t> (model::paramIndex (lock.param));
            state.stepLocked.set (p);
            state.stepValue[p] = lock.value;
        }
    }

    // Trig Lock : ses p-locks s'ajoutent à ceux en vigueur, ou les remplacent quand la piste n'a
    // aucun trig Sample (sinon rien ne les ferait jamais revenir à la part).
    void SamplerProcessor::lockLive (const seq::TrigEvent& event) noexcept
    {
        const auto t = static_cast<std::size_t> (event.track);

        // Les p-locks d'un autre pattern ne s'ajoutent pas.
        if (liveContinuous[t] || liveTrigPattern[t] != event.patternId)
            scenes[t].stepLocked.reset();

        storeLocks (event);
        liveTrigPattern[t] = event.patternId;
        updateLiveTrack (event.track, blockClock + event.offset);
    }
}
