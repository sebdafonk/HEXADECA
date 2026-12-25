#include <decatrack/core/render/SamplerProcessor.h>
#include <decatrack/core/seq/TrigParams.h>

#include <algorithm>

// Notes reçues (pistes en MIDI IN). Comme le jeu en direct (SamplerPlay.cpp), une note est un trig
// Sample fabriqué : même son qu'un trig (part, scènes, filtre, EQ, effets, LFO). La correspondance
// des notes est celle de l'export MIDI, pour qu'un clip exporté se rejoue tel quel.
namespace decatrack::render
{
    namespace
    {
        constexpr int kSliceNote = 36; // slice 1 (midifile::kSliceBaseNote)
        constexpr int kAllSoundOff = 120;
        constexpr int kAllNotesOff = 123;

        bool isNoteStart (const seq::MidiEvent& e) noexcept { return (e.status & 0xF0) == 0x90 && e.velocity > 0; }
    }

    void SamplerProcessor::prepareMidiInput()
    {
        incomingMidi.reserve();
        incomingRead = 0;
        releaseMidiNotes();
    }

    void SamplerProcessor::advance (int offset, bool including) noexcept
    {
        const auto& output = *listener.output;
        const auto render = [&] (int end)
        {
            renderSegment (output, listener.position, end);
            listener.position = std::max (listener.position, end);
        };
        const auto timeOf = [&] (std::size_t i)
        {
            return std::clamp (incomingMidi[i].offset, 0, std::max (output.numSamples - 1, 0));
        };

        // Dans l'ordre du temps : départs reportés (TRIG QUANT), reprises des pads RETRIGS, puis les
        // notes reçues au même instant.
        constexpr int kNever = 1 << 30;

        for (;;)
        {
            const int quantized = nextDeferred (offset, including);
            const int retrig = nextRetrig (offset, including);
            int midiAt = incomingRead < incomingMidi.size() ? timeOf (incomingRead) : kNever;

            if (midiAt > offset || (midiAt == offset && ! including))
                midiAt = kNever;

            const int quantizedAt = quantized < 0 ? kNever
                                                  : std::max<int> (0, static_cast<int> (deferred[static_cast<std::size_t> (quantized)].at - blockClock));
            const int retrigAt = retrig < 0 ? kNever : retrigDue (retrig);

            if (quantized >= 0 && quantizedAt <= retrigAt && quantizedAt <= midiAt)
            {
                render (quantizedAt);
                startDeferred (quantized, quantizedAt);
            }
            else if (retrig >= 0 && retrigAt <= midiAt)
            {
                render (retrigAt);
                repeatRetrig (retrig, retrigAt);
            }
            else if (midiAt != kNever)
            {
                auto end = incomingRead + 1;

                while (end < incomingMidi.size() && timeOf (end) == midiAt)
                    ++end;

                render (midiAt);

                // Au même instant, les note off d'abord : deux notes qui se suivent ne se coupent pas.
                for (const bool starts : { false, true })
                    for (auto i = incomingRead; i < end; ++i)
                        if (isNoteStart (incomingMidi[i]) == starts)
                            applyMidiInput (incomingMidi[i], midiAt);

                incomingRead = end;
            }
            else
                break;
        }

        render (offset);
    }

    void SamplerProcessor::applyMidiInput (const seq::MidiEvent& event, int offset) noexcept
    {
        const int type = event.status & 0xF0;
        const int channel = event.channel();

        if (isNoteStart (event))
        {
            auto setup = keyboardSetup();

            if (setup.autoChannel == channel) // canal AUTO : comme le canal commun
                setup.channel = channel;

            if (setup.channel == channel) // canal commun du clavier : la piste choisie, et elle seule
            {
                playKeyboardNote (setup.track, event.note, event.velocity, offset, setup);
                return;
            }

            for (int t = 0; t < kNumTracks; ++t)
            {
                if (project->trackMidiChannel (t) != channel)
                    continue;

                if (t == recordTrack && recordPads >= 0) // armée, pads à l'écran : la note les suit
                {
                    KeyboardSetup pads { KeyboardSetup::kTrackChannels, t, static_cast<KeyboardAction> (recordPads),
                                         setup.track == t ? setup.slot : 0 };
                    playKeyboardNote (t, event.note, event.velocity, offset, pads);
                }
                else if (project->trackMidiInput (t)) // MIDI IN de la piste : prioritaire sur le clavier
                    startMidiNote (t, event.note, event.velocity, offset);
                else if (setup.channel == KeyboardSetup::kTrackChannels)
                    playKeyboardNote (t, event.note, event.velocity, offset, setup);
                else if (t == recordTrack) // armée : elle écoute son canal, comme en MIDI IN
                    startMidiNote (t, event.note, event.velocity, offset);
            }

            return;
        }

        const bool off = type == 0x80 || type == 0x90;
        const bool allOff = type == 0xB0 && (event.note == kAllSoundOff || event.note == kAllNotesOff);

        if (! off && ! allOff)
            return;

        releaseKeyboardNotes (channel, event.note, allOff);
        releaseRecordedNote (channel, event.note, allOff, offset);

        // Une note tenue se relâche même si la piste a quitté le MIDI IN ou changé de canal.
        for (int t = 0; t < kNumTracks; ++t)
        {
            auto& held = midiHeld[static_cast<std::size_t> (t)];

            if (held >= 0 && held / 128 == channel - 1 && (allOff || held % 128 == event.note))
            {
                releaseDeferred (t);
                voices[static_cast<std::size_t> (t)].release();
                held = -1;
            }
        }
    }

    // Découpée : le slot a des slices et la piste s'en sert (part, ou p-lock dans le pattern).
    bool SamplerProcessor::isSliced (int track, const model::TrackSound& sound) const noexcept
    {
        if (! project->sampleSetup (sound.machine, sound.sampleSlot).hasSlices())
            return false;

        if (sound.param (model::ParamId::Slice) >= 0.5f)
            return true;

        const auto& pattern = seq::patternOfId (*project, livePattern);

        for (int s = 0; s < pattern.trackLength (track); ++s)
        {
            const auto& step = pattern.step (track, s);
            const auto* lock = step.findLock (model::ParamId::Slice);

            if (step.trig == model::TrigType::Sample && lock != nullptr && lock->value >= 0.5f)
                return true;
        }

        return false;
    }

    void SamplerProcessor::startMidiNote (int track, int note, int velocity, int offset) noexcept
    {
        const auto& pattern = seq::patternOfId (*project, livePattern);
        const auto& part = project->part (model::bankOfId (livePattern), pattern.partIndex);
        auto sound = part.track (track);

        if (model::isLiveMachine (sound.machine) || project->isMaster (track))
            return;

        retrigs[static_cast<std::size_t> (track)].active = false; // la note reçue reprend la piste
        const int heldKey = heldNoteKey (project->trackMidiChannel (track), note);

        if (deferManual (track, sound, sound.sampleSlot, offset,
                         { false, false, DeferredStart::Kind::Midi, 0, {}, note, velocity, heldKey }))
        {
            midiHeld[static_cast<std::size_t> (track)] = heldKey;
            return;
        }

        listener.shapeSound (offset, track, part, sound);
        playStep.locks.clear();
        playStep.setLock (model::ParamId::Volume, static_cast<float> (velocity) / 127.0f);
        float wanted = sound.param (model::ParamId::Pitch);

        if (isSliced (track, sound))
        {
            const int slice = note - kSliceNote;

            if (slice < 0 || slice >= project->sampleSetup (sound.machine, sound.sampleSlot).slices)
                return;

            playStep.setLock (model::ParamId::Slice, static_cast<float> (slice + 1));
        }
        else
        {
            wanted = static_cast<float> (note - seq::kMidiBaseNote);
            playStep.setLock (model::ParamId::Pitch, wanted);
        }

        const int key = heldNoteKey (project->trackMidiChannel (track), note);
        const auto* lock = playStep.findLock (model::ParamId::Slice);
        recordNote (track, key, lock != nullptr ? model::ParamId::Slice : model::ParamId::Pitch,
                    lock != nullptr ? lock->value : model::clampParam (model::ParamId::Pitch, wanted), false, velocity, offset);

        seq::TrigEvent event;
        event.offset = offset;
        event.track = track;
        event.patternId = livePattern;
        event.part = &part;
        event.tick = ++playedNotes; // graine des LFO aléatoires
        event.step = &playStep;
        event.sound = &sound;
        event.samplesPerStep = samplesPerQuarter * pattern.trackStepPpq (track);

        const int before = noteCount;
        playedExtraPitch = static_cast<double> (wanted - model::clampParam (model::ParamId::Pitch, wanted));
        triggerVoice (event);
        playedExtraPitch = 0.0;

        if (noteCount == before) // slot vide
            return;

        voices[static_cast<std::size_t> (track)].setGate (-1); // tenue jusqu'au note off
        midiHeld[static_cast<std::size_t> (track)] = key;
    }
}
