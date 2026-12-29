#include "ProjectFormat.h"

#include <decatrack/core/model/OctaMode.h>
#include <decatrack/core/model/PresetFormat.h>
#include <decatrack/core/model/ProjectSerializer.h>

namespace decatrack::model
{
    namespace
    {
        using serial::ByteWriter;

        std::uint8_t byte (int v) noexcept { return static_cast<std::uint8_t> (v); }

        // Chunk ouvert pendant la portée de l'objet.
        class Chunk
        {
        public:
            Chunk (ByteWriter& w, std::uint32_t tag) : writer (w), marker (w.beginChunk (tag)) {}
            ~Chunk() { writer.endChunk (marker); }

            Chunk (const Chunk&) = delete;
            Chunk& operator= (const Chunk&) = delete;

        private:
            ByteWriter& writer;
            std::size_t marker;
        };

        void writeStep (ByteWriter& w, const Step& step)
        {
            if (step.trig != TrigType::None)
            {
                Chunk c (w, format::kTrig);
                w.u8 (static_cast<std::uint8_t> (step.trig));
            }

            for (const auto& lock : step.locks)
            {
                Chunk c (w, format::kLock);
                w.u16 (static_cast<std::uint16_t> (lock.param));
                w.f32 (lock.value);
            }

            if (! step.condition.isNone())
            {
                Chunk c (w, format::kCondition);
                w.u8 (static_cast<std::uint8_t> (step.condition.type));
                w.u8 (step.condition.a);
                w.u8 (step.condition.b);
            }

            if (step.microTiming != 0)
            {
                Chunk c (w, format::kMicroTiming);
                w.i32 (step.microTiming);
            }

            if (step.record)
                Chunk c (w, format::kRecordTrig);

            if (step.slide)
                Chunk c (w, format::kSlideTrig);

            if (step.oneShot || step.recordOneShot)
            {
                Chunk c (w, format::kOneShot);
                w.u8 (static_cast<std::uint8_t> ((step.oneShot ? 1 : 0) | (step.recordOneShot ? 2 : 0)));
            }
        }

        void writePattern (ByteWriter& w, const Pattern& pattern)
        {
            {
                Chunk c (w, format::kPatternLength);
                w.u8 (byte (pattern.length));
            }
            {
                Chunk c (w, format::kPatternPart);
                w.u8 (byte (pattern.partIndex));
            }

            if (pattern.scale != PatternScale::One)
            {
                Chunk c (w, format::kPatternScale);
                w.u8 (static_cast<std::uint8_t> (pattern.scale));
            }

            if (pattern.infinite)
            {
                Chunk c (w, format::kPatternInfinite);
                w.u8 (1);
            }

            if (pattern.chainAfter > 0)
            {
                Chunk c (w, format::kPatternChainAfter);
                w.u16 (static_cast<std::uint16_t> (pattern.chainAfter));
            }

            if (pattern.tempo > 0.0)
            {
                Chunk c (w, format::kPatternTempo);
                w.f64 (pattern.tempo);
            }

            if (pattern.swing != kMinSwing)
            {
                Chunk c (w, format::kPatternSwing);
                w.u8 (byte (pattern.swing));
            }

            for (int t = 0; t < kNumTracks; ++t)
            {
                const auto& track = pattern.tracks[static_cast<std::size_t> (t)];
                const auto& steps = track.steps;
                bool anyStep = track.length != kFollowPatternLength || track.swing != kFollowPatternSwing
                               || track.scale != kFollowPatternScale;

                for (const auto& s : steps)
                    anyStep = anyStep || ! s.isDefault();

                if (! anyStep)
                    continue;

                Chunk trackChunk (w, format::kPatternTrack);
                w.u8 (byte (t));

                if (track.length != kFollowPatternLength)
                {
                    Chunk c (w, format::kTrackLength);
                    w.u8 (byte (track.length));
                }

                if (track.swing != kFollowPatternSwing)
                {
                    Chunk c (w, format::kTrackSwing);
                    w.u8 (byte (track.swing));
                }

                if (track.scale != kFollowPatternScale)
                {
                    Chunk c (w, format::kTrackScale);
                    w.u8 (byte (track.scale));
                }

                for (int s = 0; s < kMaxSteps; ++s)
                {
                    const auto& step = steps[static_cast<std::size_t> (s)];

                    if (step.isDefault())
                        continue;

                    Chunk stepChunk (w, format::kStep);
                    w.u8 (byte (s));
                    writeStep (w, step);
                }
            }
        }

        void writeBank (ByteWriter& w, const Bank& bank, bool octatrack)
        {
            for (int p = 0; p < kPatternsPerBank; ++p)
            {
                const auto& pattern = bank.patterns[static_cast<std::size_t> (p)];

                if (pattern.isDefault())
                    continue;

                Chunk c (w, format::kPattern);
                w.u8 (byte (p));
                writePattern (w, pattern.get());
            }

            for (int p = 0; p < kPartsPerBank; ++p)
            {
                const auto& part = bank.parts[static_cast<std::size_t> (p)];

                if (part == layoutDefaultPart (octatrack))
                    continue;

                Chunk c (w, format::kPart);
                w.u8 (byte (p));
                format::writePart (w, part.get(), octatrack);
            }

            for (int p = 0; p < kPartsPerBank; ++p)
            {
                const auto& saved = bank.savedParts[static_cast<std::size_t> (p)];

                if (! saved) // une copie mémorisée s'écrit même aux valeurs par défaut
                    continue;

                Chunk c (w, format::kSavedPart);
                w.u8 (byte (p));
                format::writePart (w, saved->get(), octatrack);
            }
        }

        bool bankIsDefault (const Bank& bank, bool octatrack)
        {
            for (const auto& p : bank.patterns)
                if (! p.isDefault())
                    return false;

            for (const auto& p : bank.parts)
                if (p != layoutDefaultPart (octatrack))
                    return false;

            for (const auto& p : bank.savedParts)
                if (p)
                    return false;

            return true;
        }
    }

    std::vector<std::uint8_t> saveProject (const Project& project)
    {
        std::vector<std::uint8_t> bytes;
        ByteWriter w (bytes);

        w.u32 (format::kMagic);
        w.u32 (kProjectFormatVersion);

        {
            Chunk c (w, format::kName);
            w.string (project.name);
        }
        {
            Chunk c (w, format::kTempo);
            w.f64 (project.tempo);
        }

        for (const auto& folder : project.sampleFolders)
        {
            Chunk c (w, format::kSampleFolder);
            w.string (folder);
        }

        if (project.masterTrack)
        {
            Chunk c (w, format::kMasterTrack);
            w.u8 (1);
            w.u8 (byte (kMasterTrack)); // son numéro (absent avant les 16 pistes : T10)
        }

        if (project.octatrack)
        {
            Chunk c (w, format::kOctaMode);
            w.u8 (1);

            if (project.octaMasterFromLast)
                w.u8 (1);
        }

        if (project.patternTempo)
        {
            Chunk c (w, format::kTempoMode);
            w.u8 (1);
        }

        if (! project.tempoSync)
        {
            Chunk c (w, format::kTempoSync);
            w.u8 (0);
        }

        if (project.selection.pattern != 0)
        {
            Chunk c (w, format::kSelectedPattern);
            w.u16 (static_cast<std::uint16_t> (project.selection.pattern));
        }

        if (! project.selection.chain.empty())
        {
            Chunk c (w, format::kChain);

            for (const int id : project.selection.chain)
                w.u16 (static_cast<std::uint16_t> (id));
        }

        if (project.crossfader != 0.0f)
        {
            Chunk c (w, format::kCrossfader);
            w.f32 (project.crossfader);
        }

        if (project.sceneMute != std::array<bool, kNumSceneSides> {})
        {
            Chunk c (w, format::kSceneMute);
            w.u8 (byte ((project.sceneMute[kSceneSideA] ? 1 : 0) + (project.sceneMute[kSceneSideB] ? 2 : 0)));
        }

        format::writeMasterLevel (w, project.masterLevelDb);
        format::writeCue (w, project.cueLevelDb, project.cuePostFader);
        format::writeInputs (w, project);
        format::writeSampleList (w, project.samples.get());

        if (! project.pool->empty())
        {
            Chunk c (w, format::kPool);

            for (const auto& preset : *project.pool)
            {
                const auto encoded = encodePreset (preset, {});
                Chunk entry (w, format::kPoolPreset);
                w.string ({ reinterpret_cast<const char*> (encoded.data()), encoded.size() });
            }
        }

        for (int t = 0; t < kNumTracks; ++t)
        {
            Chunk trackChunk (w, format::kTrack);
            w.u8 (byte (t));

            {
                Chunk c (w, format::kMidiChannel);
                w.u8 (byte (project.trackMidiChannel (t)));
            }

            if (project.trackMidiInput (t))
            {
                Chunk c (w, format::kMidiInput);
                w.u8 (1);
            }

            format::writeTrackMix (w, project.trackMix (t));
        }

        for (int b = 0; b < kNumBanks; ++b)
        {
            const auto& bank = project.banks[static_cast<std::size_t> (b)];

            if (bankIsDefault (bank, project.octatrack))
                continue;

            Chunk c (w, format::kBank);
            w.u8 (byte (b));
            writeBank (w, bank, project.octatrack);
        }

        return bytes;
    }
}
