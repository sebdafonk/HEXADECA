#include <decatrack/core/render/SamplerProcessor.h>

#include <algorithm>
#include <cmath>

// Enregistrement des notes sur les pas. Le thread audio choisit le pas (le plus proche, à
// l'échantillon de la note) et mesure la durée ; l'interface écrit le projet.
namespace decatrack::render
{
    void SamplerProcessor::prepareNoteRecord() noexcept
    {
        heldRecord = {};
        playedTicks.fill ({});
        recordRunning = false;
    }

    void SamplerProcessor::beginNoteRecordBlock (const Transport& transport) noexcept
    {
        const int wanted = recordRequest.load (std::memory_order_relaxed);
        const int next = wanted >= 0 && (wanted & 255) < kNumTracks ? wanted & 255 : -1;
        recordPads = wanted >= 0 ? (wanted >> 8) - 1 : -1;
        const bool moved = transport.justStarted() || transport.justStopped() || transport.jumped();

        // Arrêt, saut ou autre piste : la note tenue s'arrête là, et les ticks ne valent plus.
        if (moved || next != recordTrack)
        {
            endRecordedNote (0);
            playedTicks.fill ({});
        }

        recordTrack = next;
        recordRunning = transport.isPlaying();
        recordPpq = transport.getBlockStartPpq();
        recordQuarter = transport.getSamplesPerQuarter();
        sequencer.setRecordingTrack (recordTrack);
    }

    bool SamplerProcessor::recordNote (int track, int key, model::ParamId param, float value, bool fromPads,
                                       int velocity, int offset) noexcept
    {
        if (track != recordTrack || ! recordRunning)
            return false;

        endRecordedNote (offset); // monophonique

        const auto at = sequencer.nearestStep (*project, track, recordPpq + offset / recordQuarter);
        const double samplesPerStep = recordQuarter * seq::patternOfId (*project, at.patternId).trackStepPpq (track);

        RecordedNote note;
        note.patternId = at.patternId;
        note.track = track;
        note.step = at.step;
        note.param = param;
        note.value = value;
        note.volume = velocity > 0 ? static_cast<float> (velocity) / 127.0f : -1.0f;
        note.microTiming = at.microTiming;
        note.fromPads = fromPads;

        if (! recordedNotes.tryPush (note)) // interface bloquée : la note n'est que jouée
            return false;

        playedTicks[static_cast<std::size_t> (track)] = { at.patternId, at.tick };
        heldRecord = { true, fromPads, key, at.patternId, track, at.step, blockClock + offset, samplesPerStep };
        return true;
    }

    void SamplerProcessor::recordPad (const PlayRequest& request) noexcept
    {
        if (request.pad < 0 || request.track != recordTrack)
            return;

        const auto& pattern = seq::patternOfId (*project, livePattern);
        const auto& sound = project->part (model::bankOfId (livePattern), pattern.partIndex).track (request.track);

        if (model::isLiveMachine (sound.machine) || project->isMaster (request.track))
            return;

        const auto action = static_cast<KeyboardAction> (request.pad);
        const auto param = action == KeyboardAction::Chrom   ? model::ParamId::Pitch
                           : action == KeyboardAction::Slice ? model::ParamId::Slice
                                                             : model::ParamId::SampleLock;
        const int value = action == KeyboardAction::Chrom   ? request.semitones
                          : action == KeyboardAction::Slice ? request.slice
                                                            : request.slot - 1;

        // Vélocité 0 : un pad joue au volume de la part, rien à verrouiller.
        // Retrig d'un pad : l'intervalle et le nombre de reprises s'écrivent au relâchement.
        if (recordNote (request.track, padRecordKey (request.track), param, static_cast<float> (value), true,
                        request.velocity, 0)
            && request.retrig > 0)
            heldRecord.retrigSamples = recordQuarter * 4.0 / request.retrig;
    }

    void SamplerProcessor::endRecordedNote (int offset) noexcept
    {
        if (! heldRecord.active)
            return;

        heldRecord.active = false;

        // Au huitième de pas, dans les bornes de Gate.
        const double steps = static_cast<double> (blockClock + offset - heldRecord.start) / heldRecord.samplesPerStep;
        const double rounded = std::max (0.125, std::round (steps * 8.0) / 8.0);

        RecordedNote note;
        note.kind = RecordedNote::Kind::Length;
        note.patternId = heldRecord.patternId;
        note.track = heldRecord.track;
        note.step = heldRecord.step;
        note.param = model::ParamId::Gate;
        note.value = model::clampParam (model::ParamId::Gate, static_cast<float> (rounded));
        note.fromPads = heldRecord.fromPads;

        if (heldRecord.retrigSamples > 0.0)
        {
            const auto held = static_cast<double> (blockClock + offset - heldRecord.start);
            note.retrigCount = static_cast<int> (std::min (64.0, std::floor (held / heldRecord.retrigSamples)));
            note.retrigSteps = static_cast<float> (heldRecord.retrigSamples / heldRecord.samplesPerStep);
        }
        recordedNotes.tryPush (note);
    }

    void SamplerProcessor::releaseRecordedNote (int channel, int note, bool all, int offset) noexcept
    {
        if (heldRecord.active && heldRecord.key >= 0 && heldRecord.key / 128 == channel - 1 && (all || heldRecord.key % 128 == note))
            endRecordedNote (offset);
    }

    bool SamplerProcessor::alreadyPlayed (const seq::TrigEvent& event) noexcept
    {
        auto& played = playedTicks[static_cast<std::size_t> (event.track)];

        if (played.patternId != event.patternId || played.tick != event.tick)
            return false;

        played = {};
        return true;
    }
}
