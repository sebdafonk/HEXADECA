#include <decatrack/core/model/Project.h>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <utility>

namespace decatrack::model
{
    namespace
    {
        std::size_t idx (int i) noexcept { return static_cast<std::size_t> (i); }
    }

    // ---- Step ---------------------------------------------------------------------------------

    void Step::setLock (ParamId param, float value)
    {
        const ParamLock lock { param, clampParam (param, value) };

        auto it = std::lower_bound (locks.begin(), locks.end(), param,
                                    [] (const ParamLock& l, ParamId p) { return l.param < p; });

        if (it != locks.end() && it->param == param)
            it->value = lock.value;
        else
            locks.insert (it, lock);
    }

    bool Step::removeLock (ParamId param)
    {
        auto it = std::find_if (locks.begin(), locks.end(), [param] (const ParamLock& l) { return l.param == param; });

        if (it == locks.end())
            return false;

        locks.erase (it);
        return true;
    }

    const ParamLock* Step::findLock (ParamId param) const noexcept
    {
        for (const auto& lock : locks)
            if (lock.param == param)
                return &lock;

        return nullptr;
    }

    // ---- Pattern ------------------------------------------------------------------------------

    void Pattern::setLength (int newLength) noexcept
    {
        length = std::clamp (newLength, 1, kMaxSteps);
    }

    void Pattern::setPartIndex (int newPart) noexcept
    {
        partIndex = std::clamp (newPart, 0, kPartsPerBank - 1);
    }

    void Pattern::setScale (PatternScale newScale) noexcept
    {
        const auto value = static_cast<int> (newScale);
        scale = value >= 0 && value < kNumPatternScales ? newScale : PatternScale::One;
    }

    void Pattern::setSwing (int percent) noexcept
    {
        swing = std::clamp (percent, kMinSwing, kMaxSwing);
    }

    void Pattern::setTempo (double bpm) noexcept
    {
        tempo = bpm > 0.0 ? std::clamp (bpm, kMinTempo, kMaxTempo) : 0.0; // NaN : aucun
    }

    void Pattern::setTrackLength (int track, int newLength) noexcept
    {
        if (isValidTrack (track))
            tracks[static_cast<std::size_t> (track)].length = std::clamp (newLength, kFollowPatternLength, kMaxSteps);
    }

    int Pattern::trackLength (int track) const noexcept
    {
        const int own = isValidTrack (track) ? tracks[static_cast<std::size_t> (track)].length : kFollowPatternLength;
        return own > 0 ? own : length;
    }

    void Pattern::setChainAfter (int steps) noexcept
    {
        chainAfter = std::clamp (steps, 0, kMaxChainAfter);
    }

    void Pattern::setTrackScale (int track, int value) noexcept
    {
        if (isValidTrack (track))
            tracks[static_cast<std::size_t> (track)].scale = value < 0 ? kFollowPatternScale : std::min (value, kNumPatternScales - 1);
    }

    bool Pattern::followsScale (int track) const noexcept
    {
        return ! isValidTrack (track) || tracks[static_cast<std::size_t> (track)].scale < 0;
    }

    PatternScale Pattern::trackScale (int track) const noexcept
    {
        return followsScale (track) ? scale : static_cast<PatternScale> (tracks[static_cast<std::size_t> (track)].scale);
    }

    void Pattern::setTrackSwing (int track, int percent) noexcept
    {
        if (isValidTrack (track))
            tracks[static_cast<std::size_t> (track)].swing = percent < kMinSwing ? kFollowPatternSwing
                                                                                : std::min (percent, kMaxSwing);
    }

    int Pattern::trackSwing (int track) const noexcept
    {
        const int own = isValidTrack (track) ? tracks[static_cast<std::size_t> (track)].swing : kFollowPatternSwing;
        return own > 0 ? own : swing;
    }

    // ---- Project ------------------------------------------------------------------------------

    void Project::setCrossfader (float position) noexcept
    {
        crossfader = position >= 0.0f ? std::min (position, 1.0f) : 0.0f;
    }

    Project::Project()
    {
        for (int t = 0; t < kNumTracks; ++t)
            tracks[idx (t)].midiChannel = defaultTrackMidiChannel (t);
    }

    const Pattern& Project::pattern (int bank, int patternIndex) const
    {
        assert (isValidBank (bank) && isValidPatternIndex (patternIndex));
        return banks[idx (bank)].patterns[idx (patternIndex)].get();
    }

    const Part& Project::part (int bank, int partIndex) const
    {
        assert (isValidBank (bank) && isValidPartIndex (partIndex));
        return banks[idx (bank)].parts[idx (partIndex)].get();
    }

    const Part& Project::partForPattern (int bank, int patternIndex) const
    {
        return part (bank, pattern (bank, patternIndex).partIndex);
    }

    int Project::trackMidiChannel (int track) const
    {
        assert (isValidTrack (track));
        return tracks[idx (track)].midiChannel;
    }

    bool Project::trackMidiInput (int track) const
    {
        assert (isValidTrack (track));
        return tracks[idx (track)].midiInput;
    }

    const TrackMix& Project::trackMix (int track) const
    {
        assert (isValidTrack (track));
        return tracks[idx (track)].mix;
    }

    const std::string& Project::flexSample (int slot) const
    {
        if (isRecorderSlot (slot)) // module 2.9 : pas de fichier
        {
            static const std::string none;
            return none;
        }

        assert (isValidFlexSlot (slot));
        return samples->flex[idx (slot)];
    }

    const std::string& Project::staticSample (int slot) const
    {
        assert (isValidStaticSlot (slot));
        return samples->statics[idx (slot)];
    }

    void Project::setFlexSample (int slot, std::string file)
    {
        if (isValidFlexSlot (slot) && samples->flex[idx (slot)] != file)
        {
            auto& list = samples.edit();
            list.flex[idx (slot)] = std::move (file);
            list.flexSetup[idx (slot)] = {};
        }
    }

    void Project::setStaticSample (int slot, std::string file)
    {
        if (isValidStaticSlot (slot) && samples->statics[idx (slot)] != file)
        {
            auto& list = samples.edit();
            list.statics[idx (slot)] = std::move (file);
            list.staticSetup[idx (slot)] = {};
        }
    }

    const SampleSetup& Project::sampleSetup (MachineType machine, int slot) const noexcept
    {

        if (machine == MachineType::Flex && isPlayableFlexSlot (slot))
            return samples->flexSetup[idx (slot)];

        if (machine == MachineType::Static && isValidStaticSlot (slot))
            return samples->staticSetup[idx (slot)];

        return kNoSampleSetup;
    }

    void Project::setSampleSetup (MachineType machine, int slot, const SampleSetup& setup)
    {
        const auto normalised = normaliseSetup (setup);

        if (sampleSetup (machine, slot) == normalised)
            return;

        if (machine == MachineType::Flex && isPlayableFlexSlot (slot))
            samples.edit().flexSetup[idx (slot)] = normalised;
        else if (machine == MachineType::Static && isValidStaticSlot (slot))
            samples.edit().staticSetup[idx (slot)] = normalised;
    }

    Pattern& Project::editPattern (int bank, int patternIndex)
    {
        assert (isValidBank (bank) && isValidPatternIndex (patternIndex));
        return banks[idx (bank)].patterns[idx (patternIndex)].edit();
    }

    Part& Project::editPart (int bank, int partIndex)
    {
        assert (isValidBank (bank) && isValidPartIndex (partIndex));
        return banks[idx (bank)].parts[idx (partIndex)].edit();
    }

    void Project::setSelection (const PatternSelection& newSelection)
    {
        selection = normalisedSelection (newSelection);
    }

    double Project::tempoOf (int patternId) const noexcept
    {
        if (! patternTempo || ! isValidPatternId (patternId))
            return tempo;

        const double own = banks[static_cast<std::size_t> (bankOfId (patternId))]
                               .patterns[static_cast<std::size_t> (patternOfId (patternId))].get().tempo;
        return own > 0.0 ? own : tempo;
    }

    void Project::setTempo (double bpm) noexcept
    {
        tempo = std::isfinite (bpm) ? std::clamp (bpm, kMinTempo, kMaxTempo) : kDefaultTempo;
    }

    void Project::setTrackMidiChannel (int track, int channel) noexcept
    {
        if (isValidTrack (track))
            tracks[idx (track)].midiChannel = std::clamp (channel, 1, kNumMidiChannels);
    }

    void Project::setTrackMidiInput (int track, bool enabled) noexcept
    {
        if (isValidTrack (track))
            tracks[idx (track)].midiInput = enabled;
    }

    void Project::setTrackMix (int track, const TrackMix& mix) noexcept
    {
        if (! isValidTrack (track))
            return;

        auto& target = tracks[idx (track)].mix;
        target = mix;
        target.setLevelDb (mix.levelDb);
        target.setBalance (mix.balance);

        if (static_cast<int> (mix.routing) >= kNumTrackRoutings)
            target.routing = TrackRouting::Auto;

        if (static_cast<int> (mix.tap) >= kNumSeparateTaps)
            target.tap = SeparateTap::PostFader;
    }

    void Project::setMasterLevel (float db) noexcept
    {
        masterLevelDb = clampMixLevel (db);
    }

    void Project::setCueLevel (float db) noexcept
    {
        cueLevelDb = clampMixLevel (db);
    }

    void Project::setInputGain (int pair, float unit) noexcept
    {
        if (pair >= 0 && pair < kNumInputPairs)
            inputGain[static_cast<std::size_t> (pair)] = unit >= 0.0f ? (unit > 1.0f ? 1.0f : unit) : (unit < 0.0f ? 0.0f : 0.5f);
    }

    void Project::setInputDirect (int pair, float unit) noexcept
    {
        if (pair >= 0 && pair < kNumInputPairs)
            inputDirect[static_cast<std::size_t> (pair)] = unit >= 0.0f ? (unit > 1.0f ? 1.0f : unit) : (unit < 0.0f ? 0.0f : 0.0f);
    }
}
