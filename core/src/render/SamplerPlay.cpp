#include <decatrack/core/render/SamplerProcessor.h>
#include <decatrack/core/seq/TrigParams.h>

#include <algorithm>
#include <cmath>

// Jeu en direct : les touches CHROM et SLICE déclenchent la piste sans passer par le séquenceur.
// La note est un trig Sample fabriqué (hauteur et slice en p-locks) : même son qu'un trig (part,
// scènes, filtre, EQ, effets, LFO), sans note MIDI.
namespace decatrack::render
{
    bool SamplerProcessor::playNote (int track, int semitones, int slice, int slot,
                                     std::optional<KeyboardAction> pad, int velocity, int retrig) noexcept
    {
        return track >= 0 && track < kNumTracks
               && plays.tryPush ({ track, semitones, slice, slot, true, pad ? static_cast<int> (*pad) : -1,
                                   velocity, retrig });
    }

    bool SamplerProcessor::releaseNote (int track) noexcept
    {
        return track >= 0 && track < kNumTracks && plays.tryPush ({ track, 0, 0, 0, false });
    }

    void SamplerProcessor::preparePlay()
    {
        PlayRequest stale;

        while (plays.tryPop (stale)) // demandes restées en file sans audio
        {
        }

        playStep.trig = model::TrigType::Sample;
        playStep.locks.reserve (4); // Pitch, Slice, SampleLock, Volume (notes MIDI) : aucune allocation ensuite
        heldKeys = 0;
        playedNotes = 0;
        cancelDeferred();
    }

    void SamplerProcessor::takePlayRequests (double quarterSamples) noexcept
    {
        PlayRequest request;
        playQuarter = quarterSamples;

        while (plays.tryPop (request))
        {
            if (request.on)
            {
                recordPad (request);
                startPlayed (request, quarterSamples, 0, request.velocity);
                continue;
            }

            retrigs[static_cast<std::size_t> (request.track)].active = false;

            const auto key = std::uint32_t { 1 } << request.track;
            const auto t = static_cast<std::size_t> (request.track);

            releaseDeferred (request.track);

            if ((heldKeys & key) != 0)
                voices[t].setGate (heldGate[t]);

            heldKeys &= ~key;

            if (heldRecord.active && heldRecord.key == padRecordKey (request.track))
                endRecordedNote (0);
        }
    }

    bool SamplerProcessor::startPlayed (const PlayRequest& request, double quarterSamples, int offset, int velocity) noexcept
    {
        const auto& pattern = seq::patternOfId (*project, livePattern);
        const auto& part = project->part (model::bankOfId (livePattern), pattern.partIndex);
        auto sound = part.track (request.track);

        if (model::isLiveMachine (sound.machine) || project->isMaster (request.track))
            return false;

        if (! repeatingPad) // une autre note sur la piste arrête les reprises
            retrigs[static_cast<std::size_t> (request.track)].active = false;

        if (deferManual (request.track, sound, request.slot > 0 ? request.slot - 1 : sound.sampleSlot, offset,
                         { false, false, DeferredStart::Kind::Pad, 0, request, 0, velocity, -1 }))
            return true;

        listener.shapeSound (offset, request.track, part, sound);
        playStep.locks.clear();
        // Le clavier CHROM va au-delà du paramètre Pitch (±24) : le reste s'ajoute à la note.
        const float wanted = sound.param (model::ParamId::Pitch) + static_cast<float> (request.semitones);
        playStep.setLock (model::ParamId::Pitch, wanted);

        if (request.slice > 0)
            playStep.setLock (model::ParamId::Slice, static_cast<float> (request.slice));

        if (request.slot > 0)
            playStep.setLock (model::ParamId::SampleLock, static_cast<float> (request.slot));

        if (velocity > 0) // note MIDI
            playStep.setLock (model::ParamId::Volume, static_cast<float> (velocity) / 127.0f);

        seq::TrigEvent event;
        event.offset = offset;
        event.track = request.track;
        event.patternId = livePattern;
        event.part = &part;
        event.tick = ++playedNotes; // graine des LFO aléatoires
        event.step = &playStep;
        event.sound = &sound;
        event.samplesPerStep = quarterSamples * pattern.trackStepPpq (request.track);

        const int before = noteCount;
        playedExtraPitch = static_cast<double> (wanted - model::clampParam (model::ParamId::Pitch, wanted));
        triggerVoice (event);
        playedExtraPitch = 0.0;

        if (noteCount == before) // slot vide
            return false;

        const auto t = static_cast<std::size_t> (request.track);
        heldKeys |= std::uint32_t { 1 } << request.track;
        heldGate[t] = seq::gateSamples (playStep, sound, event.samplesPerStep);
        voices[t].setGate (-1); // tenue tant que la touche est enfoncée
        keyHeld[t] = -1;        // un pad reprend la piste au clavier MIDI

        if (request.retrig > 0 && ! repeatingPad)
            retrigs[t] = { true, static_cast<double> (blockClock + offset) + quarterSamples * 4.0 / request.retrig, request };

        return true;
    }

    int SamplerProcessor::retrigDue (int track) const noexcept
    {
        const auto at = std::llround (retrigs[static_cast<std::size_t> (track)].at) - blockClock;
        return static_cast<int> (std::max<std::int64_t> (0, at));
    }

    int SamplerProcessor::nextRetrig (int offset, bool including) const noexcept
    {
        int best = -1;

        for (int t = 0; t < kNumTracks; ++t)
        {
            if (! retrigs[static_cast<std::size_t> (t)].active)
                continue;

            const int due = retrigDue (t);

            if ((due < offset || (due == offset && including)) && (best < 0 || due < retrigDue (best)))
                best = t;
        }

        return best;
    }

    void SamplerProcessor::repeatRetrig (int track, int offset) noexcept
    {
        auto& retrig = retrigs[static_cast<std::size_t> (track)];
        retrig.at += std::max (1.0, playQuarter * 4.0 / retrig.request.retrig);
        repeatingPad = true;
        startingDeferred = true; // TRIG QUANT : la première note seulement
        const bool sounded = startPlayed (retrig.request, playQuarter, offset, retrig.request.velocity);
        startingDeferred = false;
        repeatingPad = false;

        if (! sounded)
            retrig.active = false;
    }
}
