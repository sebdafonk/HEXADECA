#pragma once

#include <decatrack/core/Transport.h>
#include <decatrack/core/model/Project.h>
#include <decatrack/core/seq/Sequencer.h>

#include <algorithm>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <vector>

namespace decatrack::test
{
    // 48 kHz, 120 BPM : une noire = 24000 échantillons, une double-croche = 6000.
    inline constexpr std::int64_t kQuarter = 24000;
    inline constexpr std::int64_t kStep = 6000;

    inline void addTrigs (model::Pattern& pattern, int track, std::initializer_list<int> steps)
    {
        for (const int s : steps)
            pattern.step (track, s).trig = model::TrigType::Sample;
    }

    inline void addAllSteps (model::Pattern& pattern, int track)
    {
        for (int s = 0; s < pattern.length; ++s)
            pattern.step (track, s).trig = model::TrigType::Sample;
    }

    inline std::vector<std::int64_t> multiples (std::int64_t spacing, int count, std::int64_t first = 0)
    {
        std::vector<std::int64_t> values;

        for (int k = 0; k < count; ++k)
            values.push_back (first + k * spacing);

        return values;
    }

    // Événement du séquenceur, à l'échantillon absolu depuis le début du rendu.
    struct SeqEvent
    {
        bool noteOn = true;          // false : note off MIDI
        std::int64_t sample = 0;
        int track = 0;
        int step = -1;               // note on seulement
        std::int64_t tick = 0;       // note on seulement
        std::int64_t gate = 0;       // note on seulement
        int channel = 0;
        int note = 0;
        int velocity = 0;            // note on seulement
        int pattern = 0;             // note on seulement, identifiant global

        bool operator== (const SeqEvent&) const = default;
    };

    // Enregistre tout ce que le séquenceur émet (alloue : hors des tests « zéro allocation »).
    class SeqRecorder final : public seq::SequencerListener
    {
    public:
        void onTrig (const seq::TrigEvent& e) noexcept override
        {
            events.push_back ({ true, blockStart + e.offset, e.track, e.stepIndex, e.tick, e.gateSamples,
                                e.midiChannel, e.midiNote, e.midiVelocity, e.patternId });
        }

        void onLockTrig (const seq::TrigEvent& e) noexcept override
        {
            lockTrigs.push_back ({ true, blockStart + e.offset, e.track, e.stepIndex, e.tick, 0, e.midiChannel, 0, 0 });
        }

        void onNoteOff (int offset, int track, int channel, int note) noexcept override
        {
            events.push_back ({ false, blockStart + offset, track, -1, 0, 0, channel, note, 0 });
        }

        std::vector<SeqEvent> trigs (int track) const
        {
            std::vector<SeqEvent> result;

            for (const auto& e : events)
                if (e.noteOn && e.track == track)
                    result.push_back (e);

            return result;
        }

        std::vector<std::int64_t> trigSamples (int track) const
        {
            std::vector<std::int64_t> result;

            for (const auto& e : trigs (track))
                result.push_back (e.sample);

            return result;
        }

        std::vector<SeqEvent> events;    // notes (trigs Sample) et note off
        std::vector<SeqEvent> lockTrigs; // trigs Lock (sans note)
        std::int64_t blockStart = 0;
    };

    struct SeqRun
    {
        double sampleRate = 48000.0;
        double bpm = 120.0;
        std::int64_t totalSamples = 48000;
        std::vector<int> blockSizes { 512 };
        std::optional<double> hostStartPpq; // sinon : horloge interne
        bool fill = false;                  // mode Fill (conditions FILL / !FILL)
    };

    // Fait tourner le séquenceur sur le pattern (0, 0) de project. Avec hostStartPpq, un hôte en
    // lecture continue depuis cette position.
    inline SeqRecorder runSequencer (const model::Project& project, const SeqRun& run)
    {
        Transport transport;
        transport.prepare (run.sampleRate);
        transport.setInternalTempo (run.bpm);
        transport.setInternalPlaying (true);

        seq::Sequencer sequencer;
        sequencer.setFill (run.fill);
        SeqRecorder recorder;
        const double samplesPerQuarter = run.sampleRate * 60.0 / run.bpm;
        std::size_t block = 0;

        while (recorder.blockStart < run.totalSamples)
        {
            const int n = static_cast<int> (std::min<std::int64_t> (run.blockSizes[block++ % run.blockSizes.size()],
                                                                    run.totalSamples - recorder.blockStart));

            if (run.hostStartPpq)
            {
                HostPosition host;
                host.isPlaying = true;
                host.bpm = run.bpm;
                host.hasPpq = true;
                host.ppqPosition = *run.hostStartPpq + static_cast<double> (recorder.blockStart) / samplesPerQuarter;
                transport.beginBlock (&host, n);
            }
            else
            {
                transport.beginBlock (nullptr, n);
            }

            sequencer.process (transport, project, recorder);
            recorder.blockStart += n;
        }

        return recorder;
    }
}
