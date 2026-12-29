#include "ExportContext.h"
#include "ExportValues.h"

#include <decatrack/core/seq/TrigParams.h>

#include <algorithm>

// Patterns : longueurs, vitesses, swing, masques des trigs, verrous, conditions et micro-timing.
namespace decatrack::external
{
    namespace
    {
        using model::ParamId;

        void setStep (std::uint8_t* mask, int step) noexcept
        {
            mask[7 - step / 8] |= static_cast<std::uint8_t> (1u << (step % 8)); // gros-boutiste
        }

        std::uint8_t scaleByte (model::PatternScale scale) noexcept
        {
            using model::PatternScale;

            switch (scale)
            {
                case PatternScale::Two:           return 0;
                case PatternScale::ThreeHalves:   return 1;
                case PatternScale::One:           return 2;
                case PatternScale::ThreeQuarters: return 3;
                case PatternScale::Half:          return 4;
                case PatternScale::OneQuarter:    return 5;
                case PatternScale::OneEighth:     return 6;
            }

            return 2;
        }

        // Les pourcentages de la machine (ImportTrigs.cpp) : le plus proche.
        constexpr std::array<int, 21> kPercents { 1, 2, 4, 6, 9, 13, 19, 25, 33, 41, 50, 59, 67, 75, 81, 87, 91, 94, 96, 98, 99 };

        std::uint8_t conditionByte (model::TrigCondition condition, SetExportReport& report) noexcept
        {
            using model::ConditionType;

            if (condition.type == ConditionType::Probability)
            {
                const auto near = std::min_element (kPercents.begin(), kPercents.end(), [&] (int a, int b)
                { return std::abs (a - condition.a) < std::abs (b - condition.a); });
                report.approximate ("trig probability: nearest percentage of the machine", *near != condition.a ? 1 : 0);
                return static_cast<std::uint8_t> (9 + (near - kPercents.begin()));
            }

            if (condition.type == ConditionType::Ratio)
            {
                int code = 30; // 1:2, 2:2, 1:3... 8:8

                for (int b = 2; b < condition.b; ++b)
                    code += b;

                return static_cast<std::uint8_t> (code + condition.a - 1);
            }

            return static_cast<std::uint8_t> (condition.type); // même ordre
        }

        // Octets d'un pas en fin de bloc : répétitions, décalage (6 bits signés) et condition.
        void writeTrigSettings (std::uint8_t* at, const model::Step& step, int count, SetExportReport& report) noexcept
        {
            const unsigned offset = static_cast<unsigned> (step.microTiming) & 0x3fu;
            const unsigned repeats = static_cast<unsigned> (std::clamp (count - 1, 0, 7));
            at[0] = static_cast<std::uint8_t> (repeats << 5 | offset >> 1);
            at[1] = static_cast<std::uint8_t> ((offset & 1u) << 7 | (step.condition.isNone() ? 0u : conditionByte (step.condition, report)));
        }

        struct PatternWriter
        {
            const model::Project& project;
            const model::Pattern& pattern;
            const model::Part& part;
            const std::vector<TrackPlan>& plans;
            std::uint8_t* out;
            SetExportReport& report;

            bool perTrack() const
            {
                if (pattern.infinite)
                    return true;

                for (int t = 0; t < kNumTracks; ++t)
                    if (pattern.trackLength (t) != pattern.length || pattern.trackScale (t) != pattern.scale)
                        return true;

                return false;
            }

            std::uint8_t lengthByte (int length) const
            {
                report.approximate ("pattern of one step: two steps on the machine", length < 2 ? 1 : 0);
                return static_cast<std::uint8_t> (std::max (length, 2));
            }

            void writeSettings()
            {
                auto* s = out + kSettingsOffset;
                s[3] = lengthByte (pattern.length);
                s[4] = scaleByte (pattern.scale);
                s[7] = static_cast<std::uint8_t> (pattern.partIndex);

                if (perTrack())
                {
                    const int master = pattern.infinite ? 0xffff : std::max (pattern.length, 2);
                    s[0] = static_cast<std::uint8_t> (master >> 8);
                    s[1] = static_cast<std::uint8_t> (master);
                    s[2] = scaleByte (pattern.scale);
                    s[5] = 1;
                }
            }

            // Longueur, vitesse et swing d'une piste (les deux derniers octets propres à MIDI).
            void writeTrackSettings (int t, std::uint8_t* block, std::size_t lengthAt, std::size_t swingAt)
            {
                if (perTrack())
                {
                    block[lengthAt] = lengthByte (pattern.trackLength (t));
                    block[lengthAt + 1] = scaleByte (pattern.trackScale (t));
                }

                block[swingAt] = static_cast<std::uint8_t> (pattern.trackSwing (t) - model::kMinSwing);
            }

            void writeAudioTrack (int t)
            {
                auto* block = out + kPatternHeaderBytes + static_cast<std::size_t> (t) * kSetTrackBytes;
                writeTrackSettings (t, block, kTrackLength, kSwingAmount);

                const auto& sound = part.track (t);
                const auto& plan = planOf (plans, pattern.partIndex, t);
                const auto& track = pattern.tracks[static_cast<std::size_t> (t)];

                // Entrées lues par les trigs d'enregistrement : REC1 (A B), REC2 (C D), REC3 (SRC3).
                const auto input = inputChoice (sound.param (ParamId::RecSource));
                const bool internal = sound.param (ParamId::RecSource2) >= 0.5f;

                for (int s = 0; s < model::kMaxSteps; ++s)
                {
                    const auto& step = track.steps[static_cast<std::size_t> (s)];

                    if (! step.isActive())
                        continue;

                    if (step.record)
                    {
                        bool any = false;

                        if (input.value != 0)
                        {
                            setStep (block + kRecordMasks + 8 * static_cast<std::size_t> (input.pair), s);
                            any = true;
                        }

                        if (internal)
                            setStep (block + kRecordMasks + 16, s);
                        else if (! any)
                            setStep (block + kRecordMasks, s);

                        if (step.recordOneShot)
                            setStep (block + kOneShotRecordMask, s);
                    }

                    int count = 1;

                    if (step.hasTrig())
                    {
                        ++report.trigs;
                        LockBlock locks;
                        locks.fill (kNoLock);
                        const int left = encodeTrack (plan, project, sound, &step, locks, report);
                        report.leave ("p-locks (settings the machine cannot lock)", left);
                        std::copy (locks.begin(), locks.end(), block + kLockTable + static_cast<std::size_t> (s) * kLockBytes);

                        const auto mask = step.trig == model::TrigType::Sample ? kTrigMask
                                        : (step.trig == model::TrigType::Trigless ? kTriglessMask : kLockOnlyMask);
                        setStep (block + mask, s);

                        if (step.slide)
                            setStep (block + kSlideMask, s);
                        if (step.isOneShot())
                            setStep (block + kOneShotMask, s);

                        if (step.trig == model::TrigType::Sample)
                            count = static_cast<int> (seq::lockedOrBase (step, sound, ParamId::TrigCount) + 0.5f);
                    }

                    writeTrigSettings (block + kTrigSettings + 2 * static_cast<std::size_t> (s), step, count, report);
                }
            }

            void writeMidiTrack (int m)
            {
                const int t = model::kOctaAudioTracks + m;
                auto* block = out + kPatternHeaderBytes + kSetTracks * kSetTrackBytes + static_cast<std::size_t> (m) * kSetMidiTrackBytes;
                writeTrackSettings (t, block, kMidiTrackLength, kMidiSwingAmount);

                const auto& sound = part.track (t);
                const auto& track = pattern.tracks[static_cast<std::size_t> (t)];
                const bool off = static_cast<int> (sound.param (ParamId::MidiChannel) + 0.5f) >= 17;

                for (int s = 0; s < model::kMaxSteps; ++s)
                {
                    const auto& step = track.steps[static_cast<std::size_t> (s)];

                    if (! step.hasTrig())
                        continue;

                    ++report.midiTrigs;
                    LockBlock locks;
                    locks.fill (kNoLock);
                    report.leave ("MIDI p-locks (settings the machine cannot lock)", encodeMidi (sound, &step, locks));
                    std::copy (locks.begin(), locks.end(), block + kMidiLockTable + static_cast<std::size_t> (s) * kLockBytes);

                    setStep (block + (step.trig == model::TrigType::Sample ? kTrigMask
                                      : (step.trig == model::TrigType::Trigless ? kTriglessMask : kLockOnlyMask)), s);

                    if (step.slide)
                        setStep (block + kMidiSlideMask, s);

                    writeTrigSettings (block + kMidiTrigSettings + 2 * static_cast<std::size_t> (s), step, 1, report);
                    report.leave ("trig repeats on MIDI tracks",
                                  seq::lockedOrBase (step, sound, ParamId::TrigCount) > 1.0f ? 1 : 0);
                }

                report.approximate ("MIDI trigs on a track with channel OFF: they send nothing",
                                    off && block[kTrigMask + 7] != 0 ? 1 : 0);
            }

            bool hasContent() const
            {
                for (const auto& track : pattern.tracks)
                    for (const auto& step : track.steps)
                        if (step.isActive())
                            return true;

                return false;
            }
        };
    }

    void writePatterns (const model::Project& project, int b, const std::vector<TrackPlan>& plans,
                        std::uint8_t* bankData, std::size_t patternBytes, SetExportReport& report)
    {
        unsigned parts = 0;
        int patterns = 0;

        for (int p = 0; p < kSetPatterns; ++p)
        {
            const auto& pattern = project.pattern (b, p);
            auto* out = bankData + kHeaderBytes + static_cast<std::size_t> (p) * patternBytes;
            PatternWriter writer { project, pattern, project.partForPattern (b, p), plans, out, report };
            writer.writeSettings();

            if (patternBytes == kSettingsOffset + kSettingsBytes140)
            {
                const int tempo = static_cast<int> (std::lround (std::clamp (project.tempoOf (model::patternId (b, p)), 30.0, 300.0) * 24.0));
                out[kSettingsOffset + 10] = static_cast<std::uint8_t> (tempo >> 8);
                out[kSettingsOffset + 11] = static_cast<std::uint8_t> (tempo);
            }

            for (int t = 0; t < kSetTracks; ++t)
            {
                writer.writeAudioTrack (t);
                writer.writeMidiTrack (t);
            }

            if (writer.hasContent())
            {
                ++patterns;
                parts |= 1u << pattern.partIndex;
                report.leave ("\"change after N steps\" setting of a pattern", pattern.chainAfter > 0 ? 1 : 0);
            }
        }

        report.patterns += patterns;
        report.banks += patterns > 0 ? 1 : 0;

        for (; parts != 0; parts &= parts - 1)
            ++report.parts;
    }
}
