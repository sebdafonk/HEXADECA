#include <decatrack/core/control/DelayControl.h>
#include <decatrack/core/render/SamplerProcessor.h>
#include <decatrack/core/seq/TrigParams.h>

#include "ParamApply.h"

#include <algorithm>

namespace decatrack::render
{
    SamplerProcessor::SamplerProcessor (rt::SnapshotExchange<model::Project>& projectExchange,
                                        sample::SampleManager& sampleManager)
        : projects (projectExchange), samples (sampleManager)
    {
    }

    void SamplerProcessor::prepare (double newSampleRate, int maxBlockSize, int)
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        scratchFrames = std::max (maxBlockSize, 1);
        scratch.assign (static_cast<std::size_t> (kChannelsPerBus) * static_cast<std::size_t> (scratchFrames), 0.0f);
        capture.assign (2 * static_cast<std::size_t> (kNumTracks + 1) * static_cast<std::size_t> (scratchFrames), 0.0f);
        noteCount = 0;
        soundingMask.store (0, std::memory_order_relaxed);

        for (auto& word : playheads)
            word.store (0, std::memory_order_relaxed);

        midi.reserve();
        mixer.prepare (sampleRate);
        sequencer.reset();
        prepareOneShots();

        for (int t = 0; t < kNumTracks; ++t)
        {
            std::array<sample::StaticStream*, kVoicesPerTrack> streams {};

            for (int v = 0; v < kVoicesPerTrack; ++v)
            {
                const int index = t * kVoicesPerTrack + v;
                streams[static_cast<std::size_t> (v)] = index < samples.numStreams() ? &samples.stream (index) : nullptr;
            }

            voices[static_cast<std::size_t> (t)].prepare (sampleRate, streams);
            effects[static_cast<std::size_t> (t)].prepare (sampleRate);
            lfos[static_cast<std::size_t> (t)].reset (t);
        }

        modulated = {};
        slides = {};
        rack.prepare (sampleRate, scratchFrames);
        prepareRecorders();
        prepareScenes();
        prepareLive();
        prepareInput();
        preparePlay();
        prepareMidiInput();
        prepareMidiMachine();
        prepareNoteRecord();
        sampleClock = blockClock = 0;
        ppqMoving = false;
        anchorSample = 0;
        anchorPpq = 0.0;
        lfoBpm = 0.0;
    }

    void SamplerProcessor::triggerVoice (const seq::TrigEvent& event) noexcept
    {
        const auto& sound = *event.sound;
        voice::SourceKind kind;

        if (model::isLiveMachine (sound.machine))
        {
            triggerLive (event);
            return;
        }

        if (sound.machine == model::MachineType::Flex)
            kind = voice::SourceKind::Flex;
        else if (sound.machine == model::MachineType::Static)
            kind = voice::SourceKind::Static;
        else
            return;

        auto& trackVoice = voices[static_cast<std::size_t> (event.track)];

        const int slot = seq::sampleSlot (*event.step, sound); // verrou de sample du pas
        const auto& setup = project->sampleSetup (sound.machine, slot);
        auto params = noteParams (sound, *event.step, event.samplesPerStep, setup, tempo);

        if (kind == voice::SourceKind::Flex && isRecorderSlot (slot)) // LOOP des réglages d'enregistrement
        {
            const int bank = model::bankOfId (event.patternId);
            const auto& part = project->part (bank, project->pattern (bank, model::patternOfId (event.patternId)).partIndex);

            if (part.track (recorderOfSlot (slot)).param (model::ParamId::RecLoop) >= 0.5f)
                params.loop = true;
        }
        triggerLfos (event, params); // LFO réglés et redémarrés ; Start, Length, Rate modulés
        params.pitch += playedExtraPitch; // 0 pour un trig du séquenceur

        if (trackVoice.trigger (*slots, kind, slot, params))
        {
            effects[static_cast<std::size_t> (event.track)].set (fxParams (sound, *event.step), true);
            const auto& trackLfos = lfos[static_cast<std::size_t> (event.track)];

            if (trackLfos.isActive() || modulated[static_cast<std::size_t> (event.track)])
                applyModulation (event.track, trackLfos.offsets (lfoTime (blockClock + event.offset)), 0);

            noteScenes (event);
            heldKeys &= ~(std::uint32_t { 1 } << event.track); // le trig remplace une note jouée
            midiHeld[static_cast<std::size_t> (event.track)] = -1;
            keyHeld[static_cast<std::size_t> (event.track)] = -1;
            ++noteCount;
        }
    }

    void SamplerProcessor::Listener::onTrig (const seq::TrigEvent& event) noexcept
    {
        processor.advance (event.offset, true);
        processor.recorders.applyDue (processor.blockClock + event.offset);

        if (model::isMidiMachine (event.sound->machine)) // machine MIDI : ni voix, ni note du séquenceur
        {
            processor.triggerMidi (event);
            return;
        }

        processor.seqNoteOn |= std::uint32_t { 1 } << event.track;
        processor.midi.noteOn (event.offset, event.midiChannel, event.midiNote, event.midiVelocity);

        if (processor.alreadyPlayed (event))
            return;

        processor.triggerVoice (event);
        processor.startSlide (event);
    }

    void SamplerProcessor::Listener::onLockTrig (const seq::TrigEvent& event) noexcept
    {
        processor.advance (event.offset, true);

        if (model::isMidiMachine (event.sound->machine))
        {
            processor.lockMidi (event);
            return;
        }

        if (event.step->trig == model::TrigType::Trigless)
            processor.applyTriglessTrig (event);
        else
            processor.applyLockTrig (event);

        processor.startSlide (event);
    }

    void SamplerProcessor::Listener::onPattern (int offset, int patternId) noexcept
    {
        if (patternId == processor.livePattern)
            return;

        processor.advance (offset, false);
        processor.changePattern (patternId);
    }

    void SamplerProcessor::applyLockTrig (const seq::TrigEvent& event) noexcept
    {
        if (model::isMidiMachine (event.sound->machine))
        {
            lockMidi (event);
            return;
        }

        if (model::isLiveMachine (event.sound->machine))
        {
            lockLive (event);
            return;
        }

        auto& trackVoice = voices[static_cast<std::size_t> (event.track)];
        const auto* playing = trackVoice.playingVoice();

        // Le freeze porte sur le delay : il vaut même quand la note s'est tue.
        if (const auto* lock = event.step->findLock (model::ParamId::Freeze))
            effects[static_cast<std::size_t> (event.track)].lockFreeze (lock->value >= 0.5f);

        if (playing == nullptr)
            return;

        if (const auto live = lockTrigParams (playing->liveParams(), *event.step))
            trackVoice.applyLive (*live);

        auto& effect = effects[static_cast<std::size_t> (event.track)];

        if (const auto params = lockTrigFxParams (effect.params(), *event.step))
            effect.set (*params, false);

        applyLockTrigLfos (event);
        lockScenes (event);
    }

    void SamplerProcessor::Listener::onNoteOff (int offset, int track, int midiChannel, int midiNote) noexcept
    {
        const auto bit = std::uint32_t { 1 } << track;

        // Une piste en machine MIDI gère elle-même ses fins de note.
        if ((processor.midiMask & bit) != 0 && (processor.seqNoteOn & bit) == 0)
            return;

        processor.seqNoteOn &= ~bit;
        processor.midi.noteOff (offset, midiChannel, midiNote);
    }

    void SamplerProcessor::renderSegment (const AudioBlockView& output, int start, int end) noexcept
    {
        while (start < end)
        {
            int n = std::min (end - start, scratchFrames);

            // Scènes et LFO : mise à jour sur la grille absolue de kControlInterval échantillons.
            if (scenesPending || anyModulation() || anySlide() || midiMask != 0)
            {
                const std::int64_t now = blockClock + start;
                const auto into = static_cast<int> (now % kControlInterval);

                if (into == 0)
                {
                    if (scenesPending)
                    {
                        updateLive (now);
                        updateScenes (now);
                    }

                    applySlides (now);

                    if (midiMask != 0)
                        updateMidiControls (now);

                    if (anyModulation())
                        updateModulation (now);
                }

                n = std::min (n, kControlInterval - into);
            }

            n = runRecorders (start, n); // avant les voix : un slot Ri joue ce qui vient d'être écrit

            float* left = scratch.data();
            float* right = scratch.data() + scratchFrames;
            const auto clock = loopClock (blockClock + start, false);
            const auto recorded = recorders.internalSources(); // sources internes à capturer

            if (recorded != 0)
                std::fill (capture.begin(), capture.end(), 0.0f);

            // La piste master se rend après toutes les autres (T8 en mode Octatrack, sinon la dernière).
            const int master = project->hasMaster() ? project->masterTrackIndex() : -1;

            for (int track = 0; track < kNumTracks; ++track)
            {
                auto& trackVoice = voices[static_cast<std::size_t> (track)];
                auto& effect = effects[static_cast<std::size_t> (track)];

                rack.runLooper (track, clock, start, n);
                const bool sounding = rack.isSounding (track);
                const bool feeds = track + 1 < kNumTracks && rack.takesNeighbor (track + 1);

                if (track == master)
                {
                    if (feeds)
                        rack.clearFeed (n);

                    continue;
                }

                // Sans note, signal continu, ni filtre, EQ ou effet actif : rien à rendre. Sinon la
                // piste passe par eux même sans note (traîne de la résonance, du delay, de la reverb).
                if (! trackVoice.isActive() && effect.isBypassed() && ! sounding)
                {
                    effect.skip (n);
                    mixer.skipTrack (track, n);

                    if (feeds)
                        rack.clearFeed (n);

                    continue;
                }

                std::fill (left, left + n, 0.0f);
                std::fill (right, right + n, 0.0f);

                if (trackVoice.isActive())
                    trackVoice.render (*slots, left, right, n);

                if (sounding)
                    rack.render (track, start, left, right, n);

                effect.process (left, right, n);

                if ((recorded >> (track + 1) & 1u) != 0)
                    captureSource (track + 1, left, right, n);
                mixer.addTrack (track, left, right, n, output, start,
                                feeds ? rack.feedLeft() : nullptr, feeds ? rack.feedRight() : nullptr);
            }

            if (master >= 0)
                renderMaster (master, output, start, n, left, right);

            if (recorded != 0)
            {
                constexpr int mainChannel = kMainOutputBus * kChannelsPerBus;

                if ((recorded & 1u) != 0 && mainChannel + 1 < output.numChannels)
                    captureSource (0, output.channels[mainChannel] + start, output.channels[mainChannel + 1] + start, n);

                runInternalRecorders (start, n);
            }

            start += n;
        }
    }

    // Piste master : les autres pistes sont déjà dans le mix principal (elle se rend en dernier). On le
    // reprend, on le fait passer par son traitement, et on le remet par sa tranche.
    void SamplerProcessor::renderMaster (int master, const AudioBlockView& output, int start, int numSamples,
                                         float* left, float* right) noexcept
    {
        constexpr int mainChannel = kMainOutputBus * kChannelsPerBus;
        const auto track = static_cast<std::size_t> (master);

        std::fill (left, left + numSamples, 0.0f);
        std::fill (right, right + numSamples, 0.0f);

        if (voices[track].isActive()) // note d'avant le passage en master : elle s'éteint sans son
        {
            voices[track].render (*slots, left, right, numSamples);
            std::fill (left, left + numSamples, 0.0f);
            std::fill (right, right + numSamples, 0.0f);
        }

        float* const mainLeft = mainChannel < output.numChannels ? output.channels[mainChannel] : nullptr;
        float* const mainRight = mainChannel + 1 < output.numChannels ? output.channels[mainChannel + 1] : nullptr;

        if (mainLeft != nullptr && mainRight != nullptr)
        {
            std::copy (mainLeft + start, mainLeft + start + numSamples, left);
            std::copy (mainRight + start, mainRight + start + numSamples, right);
            std::fill (mainLeft + start, mainLeft + start + numSamples, 0.0f);
            std::fill (mainRight + start, mainRight + start + numSamples, 0.0f);
        }

        effects[track].process (left, right, numSamples);
        mixer.addTrack (master, left, right, numSamples, output, start);
    }

    int SamplerProcessor::applyTempo (Transport& transport, int maxSamples) noexcept
    {
        const auto* current = projects.acquireLatest();

        if (current == nullptr || ! current->patternTempo || maxSamples <= 0)
            return maxSamples;

        if (! transport.internalRunning()) // à l'arrêt : celui de la sélection
        {
            transport.setInternalTempo (current->tempoOf (sequencer.patternAt (*current, 0.0, true).patternId));
            return maxSamples;
        }

        // Un demi-échantillon du bloc précédent : la frontière vient d'être atteinte à cela près.
        const double tolerance = 0.5 / transport.getSamplesPerQuarter();
        const double ppq = transport.nextInternalPpq();
        const auto span = sequencer.upcomingSpan (*current, ppq, transport.internalStarting(), tolerance);
        const double bpm = current->tempoOf (span.patternId);
        transport.setInternalTempo (bpm);

        const double samplesLeft = (span.startQuarters + span.quarters - ppq) * transport.getSampleRate() * 60.0 / bpm;

        if (! (samplesLeft < maxSamples))
            return maxSamples;

        return samplesLeft < 1.0 ? 1 : static_cast<int> (samplesLeft + 0.5);
    }

    void SamplerProcessor::process (Transport& transport, const AudioBlockView& output) noexcept
    {
        midi.clear();
        blockClock = sampleClock;
        midiMachine.beginBlock (blockClock);
        sampleClock += output.numSamples;
        slots = samples.acquireSlots();
        project = projects.acquireLatest();

        if (slots == nullptr || project == nullptr)
        {
            pendingInput.fill (nullptr);
            rack.endBlock();
            recorders.endBlock();
            incomingMidi.clear();
            return;
        }

        tempo = transport.getBpm();
        applyInput (output);
        beginLfoBlock (transport);
        beginSceneBlock();

        for (auto& effect : effects)
            effect.setTempo (transport.getSamplesPerQuarter());

        const auto frozen = freeze.load (std::memory_order_relaxed);
        const int rate = freezeRateDivisor.load (std::memory_order_relaxed);
        const double loop = rate > 0 ? 4.0 / rate
                                     : freezeLoop.load (std::memory_order_relaxed) * control::kFreezeUnitQuarters;

        for (int t = 0; t < kNumTracks; ++t)
            effects[static_cast<std::size_t> (t)].holdFreeze ((frozen >> t & 1u) != 0, loop);

        if (transport.justStopped())
        {
            for (auto& v : voices)
                v.release();

            releaseMidiNotes();
            stopMidiMachine();
            cancelDeferred();

            for (auto& effect : effects) // sinon la boucle d'un p-lock tournerait sans fin
                effect.releaseFreeze();
        }

        listener.output = &output;
        listener.position = 0;
        beginLiveBlock (transport);
        beginRecorderBlock (transport);
        beginNoteRecordBlock (transport);

        // Projet changé, arrêt ou premier bloc : les machines avant les gains, puis les touches du
        // looper (qui lisent les réglages des pistes).
        if (machinesDirty)
            configureMachines();

        mixer.beginBlock (*project, activeOutputs.load (std::memory_order_relaxed), chainedMask);
        rack.takeCommands (loopClock (blockClock, liveRelocated));
        takeRecorderCommands();
        sequencer.setFill (fill.load (std::memory_order_relaxed));
        takeOneShotCommands();
        takePlayRequests (transport.getSamplesPerQuarter()); // avant les trigs : le séquenceur l'emporte
        sequencer.process (transport, *project, listener);
        advance (output.numSamples, false);
        midiMachine.runUntil (blockClock + output.numSamples - 1, midi);
        incomingMidi.clear();
        incomingRead = 0;
        listener.output = nullptr;
        project = nullptr;
        mixer.endBlock (output);
        rack.endBlock();
        recorders.endBlock();

        std::uint32_t mask = 0;

        for (int t = 0; t < kNumTracks; ++t)
        {
            const auto& trackVoice = voices[static_cast<std::size_t> (t)];
            const auto* playing = trackVoice.playingVoice();
            playheads[static_cast<std::size_t> (t)].store (playing != nullptr ? playing->playhead().pack() : 0, std::memory_order_relaxed);

            if (trackVoice.isActive() || rack.isSounding (t))
                mask |= std::uint32_t { 1 } << t;
        }

        soundingMask.store (mask, std::memory_order_relaxed);
        publishOneShots();
    }
}
