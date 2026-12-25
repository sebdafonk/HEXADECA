#include "ProjectFormat.h"

#include <decatrack/core/model/MixSettings.h>
#include <decatrack/core/model/Project.h>

#include <tuple>

namespace decatrack::model::format
{
    namespace
    {
        void writeF32 (serial::ByteWriter& w, std::uint32_t tag, float value)
        {
            const auto marker = w.beginChunk (tag);
            w.f32 (value);
            w.endChunk (marker);
        }

        void writeU8 (serial::ByteWriter& w, std::uint32_t tag, int value)
        {
            const auto marker = w.beginChunk (tag);
            w.u8 (static_cast<std::uint8_t> (value));
            w.endChunk (marker);
        }
    }

    void writeTrackMix (serial::ByteWriter& w, const TrackMix& mix)
    {
        const TrackMix defaults;

        if (mix.levelDb != defaults.levelDb) writeF32 (w, kMixLevel, mix.levelDb);
        if (mix.balance != defaults.balance) writeF32 (w, kMixBalance, mix.balance);
        if (mix.mute) writeU8 (w, kMixMute, 1);
        if (mix.solo) writeU8 (w, kMixSolo, 1);
        if (mix.cue) writeU8 (w, kMixCue, 1);
        if (mix.routing != defaults.routing) writeU8 (w, kMixRouting, static_cast<int> (mix.routing));
        if (mix.tap != defaults.tap) writeU8 (w, kMixTap, static_cast<int> (mix.tap));
    }

    void writeMasterLevel (serial::ByteWriter& w, float masterLevelDb)
    {
        if (masterLevelDb != 0.0f)
            writeF32 (w, kMasterLevel, masterLevelDb);
    }

    void writeCue (serial::ByteWriter& w, float cueLevelDb, bool cuePostFader)
    {
        if (cueLevelDb != 0.0f)
            writeF32 (w, kCueLevel, cueLevelDb);

        if (cuePostFader)
            writeU8 (w, kCuePost, 1);
    }

    void writeInputs (serial::ByteWriter& w, const Project& project)
    {
        const Project defaults;

        for (const auto [tag, values, base] : { std::tuple { kInputGain, &project.inputGain, &defaults.inputGain },
                                                std::tuple { kInputDirect, &project.inputDirect, &defaults.inputDirect } })
        {
            if (*values == *base)
                continue;

            const auto marker = w.beginChunk (tag);
            w.f32 ((*values)[0]);
            w.f32 ((*values)[1]);
            w.endChunk (marker);
        }
    }

    bool readInputChunk (std::uint32_t tag, serial::ByteReader& body, Project& project, bool& handled)
    {
        handled = tag == kInputGain || tag == kInputDirect;

        if (! handled)
            return true;

        float values[kNumInputPairs] {};

        for (auto& v : values)
            if (! body.f32 (v))
                return false;

        for (int pair = 0; pair < kNumInputPairs; ++pair)
        {
            if (tag == kInputGain)
                project.setInputGain (pair, values[pair]);
            else
                project.setInputDirect (pair, values[pair]);
        }

        return true;
    }

    bool readTrackMixChunk (std::uint32_t tag, serial::ByteReader& body, TrackMix& mix, bool& handled)
    {
        handled = true;

        if (tag == kMixLevel || tag == kMixBalance)
        {
            float value = 0.0f;
            if (! body.f32 (value)) return false;

            if (tag == kMixLevel)
                mix.setLevelDb (value);
            else
                mix.setBalance (value);

            return true;
        }

        if (tag == kMixMute || tag == kMixSolo || tag == kMixCue || tag == kMixRouting || tag == kMixTap)
        {
            std::uint8_t value = 0;
            if (! body.u8 (value)) return false;

            if (tag == kMixMute)
                mix.mute = value != 0;
            else if (tag == kMixSolo)
                mix.solo = value != 0;
            else if (tag == kMixCue)
                mix.cue = value != 0;
            else if (tag == kMixRouting && value < kNumTrackRoutings)
                mix.routing = static_cast<TrackRouting> (value);
            else if (tag == kMixTap && value < kNumSeparateTaps)
                mix.tap = static_cast<SeparateTap> (value);

            return true;
        }

        handled = false;
        return true;
    }
}
