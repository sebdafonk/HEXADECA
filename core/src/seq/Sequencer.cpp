#include <decatrack/core/seq/Sequencer.h>
#include <decatrack/core/seq/TrigParams.h>

#include <algorithm>
#include <climits>
#include <cmath>

namespace decatrack::seq
{
    void Sequencer::setPattern (int bank, int pattern) noexcept
    {
        forcedId = model::isValidBank (bank) && model::isValidPatternIndex (pattern) ? model::patternId (bank, pattern) : 0;
    }

    void Sequencer::reset() noexcept
    {
        held = {};
        clearPending();
        conditions.reset();
        spentPlay = spentRecord = 0;
        haveStart = false;
        needsSync = true;
        pendingChange = false;
        origin = 0;
    }

    int Sequencer::stepOfTick (std::int64_t tick, int length) noexcept
    {
        const std::int64_t n = length > 0 ? length : 1;
        return static_cast<int> (((tick % n) + n) % n);
    }

    void Sequencer::releaseAll (SequencerListener& listener) noexcept
    {
        for (int track = 0; track < kNumTracks; ++track)
        {
            auto& note = held[static_cast<std::size_t> (track)];

            if (note.active)
                listener.onNoteOff (0, track, note.channel, note.note);

            note.active = false;
        }
    }

    void Sequencer::flushNoteOffs (std::int64_t upTo, SequencerListener& listener) noexcept
    {
        // Dans l'ordre du temps ; à égalité, dans l'ordre des pistes.
        for (;;)
        {
            int next = -1;

            for (int track = 0; track < kNumTracks; ++track)
            {
                const auto& note = held[static_cast<std::size_t> (track)];

                if (note.active && note.offAt <= upTo
                    && (next < 0 || note.offAt < held[static_cast<std::size_t> (next)].offAt))
                    next = track;
            }

            if (next < 0)
                return;

            auto& note = held[static_cast<std::size_t> (next)];
            listener.onNoteOff (static_cast<int> (note.offAt), next, note.channel, note.note);
            note.active = false;
        }
    }

    void Sequencer::firePending (std::int64_t upTo, const Context& context) noexcept
    {
        // Dans l'ordre du temps ; à égalité, pas de la grille puis piste croissants. Un changement
        // de pattern passe avant les trigs de son pas.
        for (;;)
        {
            const int next = nextPending (upTo);

            if (patternChange.active && patternChange.offset <= upTo)
            {
                const auto* first = next >= 0 ? &pending[static_cast<std::size_t> (next)] : nullptr;

                if (first == nullptr || patternChange.offset < first->offset
                    || (patternChange.offset == first->offset && patternChange.unit <= first->unit))
                {
                    patternChange.active = false;
                    context.listener.onPattern (static_cast<int> (patternChange.offset), patternChange.patternId);
                    continue;
                }
            }

            if (next < 0)
                return;

            const auto trig = pending[static_cast<std::size_t> (next)];
            pending[static_cast<std::size_t> (next)] = pending[static_cast<std::size_t> (--pendingCount)];
            fireTrig (trig, context);
        }
    }

    void Sequencer::fireTrig (const PendingTrig& trig, const Context& context) noexcept
    {
        const int offset = static_cast<int> (trig.offset);
        const int track = trig.track;
        flushNoteOffs (offset, context.listener);

        const auto& pattern = patternOfId (context.project, trig.patternId);
        const auto& part = context.project.part (model::bankOfId (trig.patternId), pattern.partIndex);
        const double samplesPerStep = context.samplesPerQuarter * pattern.trackStepPpq (track);
        const int length = pattern.trackLength (track);
        const int stepIndex = stepOfTick (trig.tick, length);
        const auto& step = pattern.step (track, stepIndex); // relu : le pattern a pu changer

        if (trig.record ? ! step.record : ! step.hasTrig())
            return;

        // Un enregistrement ne compte pas pour les conditions PRE et NEI ; une reprise (retrig, TRIG
        // COUNT) suit la condition de son trig, déjà évaluée.
        const bool repeated = trig.repeat > 0 || trig.countRepeat > 0;

        // One-shot désarmé : comme un pas sans trig (ni condition évaluée).
        const bool once = trig.record ? step.isRecordOneShot() : step.isOneShot();
        auto& spent = trig.record ? spentRecord : spentPlay;
        const auto trackBit = std::uint32_t { 1 } << track;

        if (once && ! repeated && (spent & trackBit) != 0)
            return;

        if (! repeated && ! conditions.evaluate (step.condition, track, trig.tick, length, trig.startTick, ! trig.record))
        {
            ++skipCount;
            return;
        }

        auto sound = part.track (track);
        context.listener.shapeSound (offset, track, part, sound);

        TrigEvent event;
        event.offset = offset;
        event.track = track;
        event.patternId = trig.patternId;
        event.part = &part;
        event.tick = trig.tick;
        event.stepIndex = stepIndex;
        event.step = &step;
        event.sound = &sound;
        event.samplesPerStep = samplesPerStep;
        event.midiChannel = context.project.trackMidiChannel (track);

        if (trig.record)
        {
            if (once)
                spent |= trackBit;

            context.listener.onRecordTrig (event);
            ++recordCount;
            return;
        }

        // MIDI IN : les notes reçues remplacent les trigs Sample (ni audio, ni note MIDI).
        // Sauf pendant l'enregistrement de la piste : on entend ce qu'on complète.
        if (step.trig == model::TrigType::Sample && context.project.trackMidiInput (track) && track != recordingTrack
            && ! model::isLiveMachine (sound.machine))
            return;

        if (repeated && step.trig != model::TrigType::Sample)
            return; // le pas a changé depuis son premier départ

        if (once && ! repeated) // le trig joue : les one-shots de la piste se désarment
            spent |= trackBit;

        event.countRepeat = trig.countRepeat;
        event.repeatDelay = trig.since;

        if (step.slide && ! repeated)
            findSlide (event, pattern, trig, context.samplesPerQuarter);

        if (step.trig == model::TrigType::Lock || step.trig == model::TrigType::Trigless)
        {
            // Trig sans note : ni note MIDI, ni coupure de la note en cours.
            context.listener.onLockTrig (event);
            ++lockCount;
            return;
        }

        // Un trig coupe les reprises du précédent ; un départ de TRIG COUNT, le retrig du départ d'avant.
        if (trig.repeat == 0)
            dropRepeats (track, trig.countRepeat == 0);

        auto& note = held[static_cast<std::size_t> (track)];

        if (note.active)
        {
            context.listener.onNoteOff (offset, track, note.channel, note.note);
            note.active = false;
        }

        event.gateSamples = gateSamples (step, sound, samplesPerStep);
        event.midiNote = midiNote (step, sound);
        event.midiVelocity = midiVelocity (step, sound);

        context.listener.onTrig (event);
        ++trigCount;

        note.active = true;
        note.offAt = offset + event.gateSamples;
        note.channel = event.midiChannel;
        note.note = event.midiNote;

        scheduleRetrig (trig, step, sound, samplesPerStep);

        if (trig.repeat == 0)
            scheduleCount (trig, step, sound);
    }

    // ---- Bloc -----------------------------------------------------------------------------------------

    void Sequencer::process (Transport& transport, const model::Project& project, SequencerListener& listener) noexcept
    {
        const int blockLength = transport.getBlockLength();
        const bool moved = transport.justStarted() || transport.justStopped() || transport.jumped();

        if (transport.justStopped())
            releaseAll (listener);

        if (moved)
        {
            clearPending(); // un trig programmé d'avant le saut n'a plus de sens
            conditions.reset();
            lastGridTick = -1;
            haveStart = false;
        }

        if (! transport.isPlaying())
            lastGridTick = -1;

        const auto target = forcedId >= 0 ? Playlist::single (forcedId) : Playlist::from (project.selection);

        // Sans lecture continue, la sélection s'applique tout de suite, ancrée au début du morceau.
        if (! transport.isPlaying() || moved || needsSync)
        {
            playing = target;
            origin = 0;
            needsSync = false;

            // En lecture, le pattern de la position : un départ au milieu d'une chaîne n'annonce
            // pas d'abord sa première entrée.
            const auto now = patternAt (project, transport.isPlaying() ? transport.getBlockStartPpq() : 0.0, false);
            playingId = now.patternId;
            playingEntry = now.entry;
            listener.onPattern (0, playingId);
        }

        pendingChange = transport.isPlaying() && ! (target == playing);

        if (transport.isPlaying())
        {
            const Context context { project, target, transport.getSamplesPerQuarter(), listener };

            transport.forEachGridTick (1.0 / static_cast<double> (kUnitsPerQuarter), [&] (int offset, std::int64_t unit)
            {
                atUnit (unit, offset, context);
            }, slot);

            firePending (static_cast<std::int64_t> (blockLength) - 1, context);
        }

        flushNoteOffs (static_cast<std::int64_t> (blockLength) - 1, listener);

        // Ce qui reste déborde sur les blocs suivants.
        for (auto& note : held)
            if (note.active)
                note.offAt -= blockLength;

        for (int i = 0; i < pendingCount; ++i)
            pending[static_cast<std::size_t> (i)].offset -= blockLength;
    }
}
