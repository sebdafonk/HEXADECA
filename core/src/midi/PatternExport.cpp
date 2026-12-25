#include <decatrack/core/midi/PatternExport.h>

#include <decatrack/core/Transport.h>
#include <decatrack/core/model/SceneMorph.h>
#include <decatrack/core/seq/Sequencer.h>
#include <decatrack/core/seq/TrigParams.h>
#include <decatrack/core/session/BankEditing.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <numeric>

namespace decatrack::midifile
{
    namespace
    {
        constexpr std::int64_t kTicksPerUnit = kTicksPerQuarter / seq::kUnitsPerQuarter;
        constexpr double kRenderBpm = 120.0; // le rendu est en ticks : seul compte le rapport avec la fréquence
        constexpr int kBlock = 4096;

        std::vector<int> validPatterns (const std::vector<int>& patterns)
        {
            std::vector<int> result;

            for (const int id : patterns)
                if (model::isValidPatternId (id))
                    result.push_back (id);

            if (result.empty())
                result.push_back (0);

            if (result.size() > static_cast<std::size_t> (model::kMaxChainLength))
                result.resize (model::kMaxChainLength);

            return result;
        }

        std::int64_t patternTicks (const model::Pattern& pattern) noexcept
        {
            return static_cast<std::int64_t> (seq::patternUnits (pattern)) * kTicksPerUnit;
        }

        class Collector final : public seq::SequencerListener
        {
        public:
            Collector (const model::Project& p, const ExportOptions& o, std::int64_t end) noexcept
                : project (p), options (o), length (end)
            {
                open.fill (-1);
            }

            std::int64_t blockStart = 0;
            std::array<std::vector<Note>, kNumTracks> notes {};
            std::array<int, kNumTracks> channels {};

            void shapeSound (int, int track, const model::Part& part, model::TrackSound& sound) noexcept override
            {
                model::morphSound (model::activeScenes (part, project.sceneMute), track, options.crossfader, sound);
            }

            void onTrig (const seq::TrigEvent& event) noexcept override
            {
                const auto track = static_cast<std::size_t> (event.track);

                if (options.track != kAllTracks && options.track != event.track)
                    return;

                const std::int64_t start = blockStart + event.offset;

                // Trig en avance du passage suivant (micro-timing négatif sur son premier pas) : il
                // est hors de la boucle exportée, son pas y joue déjà à la frontière du début.
                const auto early = std::llround (-event.step->microTiming * event.samplesPerStep / model::kMicroTimingDivisions);

                // Une reprise (retrig, TRIG COUNT) suit le sort de son trig.
                if (event.step->microTiming < 0 && start - event.repeatDelay + early >= length)
                    return;

                channels[track] = event.midiChannel;
                open[track] = static_cast<int> (notes[track].size());
                notes[track].push_back ({ start, std::max<std::int64_t> (1, length - start), noteFor (event), event.midiVelocity });
            }

            void onNoteOff (int offset, int track, int, int) noexcept override
            {
                const auto t = static_cast<std::size_t> (track);

                if (open[t] < 0)
                    return;

                auto& note = notes[t][static_cast<std::size_t> (open[t])];
                note.length = std::clamp<std::int64_t> (blockStart + offset - note.start, 1, std::max<std::int64_t> (1, length - note.start));
                open[t] = -1;
            }

        private:
            int noteFor (const seq::TrigEvent& event) const noexcept
            {
                const auto& setup = project.sampleSetup (event.sound->machine, seq::sampleSlot (*event.step, *event.sound));
                const int slice = model::sliceIndex (setup, seq::lockedOrBase (*event.step, *event.sound, model::ParamId::Slice));
                return slice >= 0 ? kSliceBaseNote + slice : event.midiNote;
            }

            const model::Project& project;
            const ExportOptions& options;
            std::int64_t length = 0;
            std::array<int, kNumTracks> open {}; // note en cours de chaque piste, -1 : aucune
        };
    }

    int autoCycles (const model::Project& project, const std::vector<int>& patterns, int track)
    {
        std::int64_t cycles = 1;
        bool probability = false;

        const auto need = [&cycles] (std::int64_t passes)
        {
            cycles = std::min<std::int64_t> (std::lcm (cycles, std::max<std::int64_t> (1, passes)), kMaxExportCycles);
        };

        for (const int id : validPatterns (patterns))
        {
            const auto& pattern = seq::patternOfId (project, id);
            const int length = std::max (pattern.length, 1);

            for (int t = 0; t < kNumTracks; ++t)
            {
                if (track != kAllTracks && t != track)
                    continue;

                const int trackLength = std::max (pattern.trackLength (t), 1);

                for (int s = 0; s < trackLength; ++s)
                {
                    const auto& step = pattern.step (t, s);

                    if (step.trig != model::TrigType::Sample)
                        continue;

                    const int turns = step.condition.type == model::ConditionType::Ratio
                                          ? std::max<int> (step.condition.b, 1) : 1;
                    need (trackLength * turns / std::gcd (length, trackLength * turns));

                    if (step.condition.type == model::ConditionType::First
                        || step.condition.type == model::ConditionType::NotFirst)
                        need ((2 * trackLength + length - 1) / length);

                    probability = probability || step.condition.type == model::ConditionType::Probability;
                }
            }
        }

        const int result = static_cast<int> (cycles);
        return probability ? std::max (result, 4) : result;
    }

    Sequence exportSequence (const model::Project& project, const ExportOptions& options)
    {
        const auto patterns = validPatterns (options.patterns);
        const int cycles = options.cycles > 0 ? std::min (options.cycles, kMaxExportCycles)
                                              : autoCycles (project, patterns, options.track);

        // La chaîne à exporter devient la sélection d'une copie (patterns et parts partagés).
        auto source = project;
        source.setSelection ({ patterns.front(), patterns });

        for (const int id : patterns) // une longueur infinie ne s'exporte pas : la longueur du pattern
            if (seq::patternOfId (source, id).infinite)
                source.editPattern (model::bankOfId (id), model::patternOfId (id)).setInfinite (false);

        for (int t = 0; t < kNumTracks; ++t) // le pattern s'exporte même sur une piste en MIDI IN
            source.setTrackMidiInput (t, false);

        Sequence sequence;
        sequence.name = session::patternName (patterns.front());

        std::int64_t length = 0;

        for (int cycle = 0; cycle < cycles; ++cycle)
            for (const int id : patterns)
            {
                const double bpm = source.tempoOf (id);

                if (sequence.tempos.empty() || sequence.tempos.back().bpm != bpm)
                    sequence.tempos.push_back ({ length, bpm });

                length += patternTicks (seq::patternOfId (source, id));
            }

        sequence.length = length;

        Transport transport;
        transport.prepare (kRenderBpm / 60.0 * kTicksPerQuarter);
        auto sequencer = std::make_unique<seq::Sequencer>();
        sequencer->setFill (options.fill);
        Collector collector (source, options, length);

        HostPosition host;
        host.isPlaying = true;
        host.bpm = kRenderBpm;
        host.hasPpq = true;

        for (std::int64_t position = 0; position < length; position += kBlock)
        {
            const int block = static_cast<int> (std::min<std::int64_t> (kBlock, length - position));
            host.ppqPosition = static_cast<double> (position) / kTicksPerQuarter;
            collector.blockStart = position;
            transport.beginBlock (&host, block);
            sequencer->process (transport, source, collector);
        }

        for (int t = 0; t < kNumTracks; ++t)
        {
            auto& notes = collector.notes[static_cast<std::size_t> (t)];

            if (! notes.empty())
                sequence.tracks.push_back ({ "T" + std::to_string (t + 1), collector.channels[static_cast<std::size_t> (t)],
                                             std::move (notes) });
        }

        return sequence;
    }

    std::string exportName (const std::string& project, const ExportOptions& options)
    {
        const auto patterns = validPatterns (options.patterns);
        auto name = (project.empty() ? std::string ("HEXADECA") : project) + " - "
                    + (patterns.size() > 1 ? std::string ("chaine") : session::patternName (patterns.front()));

        if (options.track != kAllTracks)
            name += " T" + std::to_string (options.track + 1);

        return name;
    }
}
