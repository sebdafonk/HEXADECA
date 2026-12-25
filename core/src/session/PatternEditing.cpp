#include <decatrack/core/session/PatternEditing.h>
#include <decatrack/core/seq/Sequencer.h>

namespace decatrack::session
{
    namespace
    {
        bool valid (PatternRef ref) noexcept
        {
            return model::isValidBank (ref.bank) && model::isValidPatternIndex (ref.pattern);
        }
    }

    int playingStep (const model::Pattern& pattern, int track, std::int64_t tick) noexcept
    {
        if (tick < 0 || ! model::isValidTrack (track))
            return -1;

        return seq::Sequencer::stepOfTick (tick, pattern.trackLength (track));
    }

    bool hasTrig (const model::Project& project, PatternRef ref, int track, int step)
    {
        if (! valid (ref) || ! model::isValidTrack (track) || ! model::isValidStep (step))
            return false;

        return project.pattern (ref.bank, ref.pattern).step (track, step).hasTrig();
    }

    bool toggleTrig (model::Project& project, PatternRef ref, int track, int step)
    {
        if (! valid (ref) || ! model::isValidTrack (track) || ! model::isValidStep (step))
            return false;

        auto& target = project.editPattern (ref.bank, ref.pattern).step (track, step);

        if (target.hasTrig())
        {
            // Le trig d'enregistrement (module 2.9) reste, avec sa condition et son micro-timing.
            model::Step empty;

            if (target.record)
            {
                empty.record = true;
                empty.recordOneShot = target.recordOneShot;
                empty.condition = target.condition;
                empty.microTiming = target.microTiming;
            }

            target = empty;
            return false;
        }

        target.trig = model::TrigType::Sample;
        return true;
    }

    void toggleTrackMute (model::Project& project, int track)
    {
        auto mix = project.trackMix (track);
        mix.mute = ! mix.mute;
        project.setTrackMix (track, mix);
    }

    void toggleTrackSolo (model::Project& project, int track)
    {
        auto mix = project.trackMix (track);
        mix.solo = ! mix.solo;
        project.setTrackMix (track, mix);
    }

    void setPatternLength (model::Project& project, PatternRef ref, int length)
    {
        if (valid (ref) && project.pattern (ref.bank, ref.pattern).length != length)
            project.editPattern (ref.bank, ref.pattern).setLength (length);
    }

    std::string utf8FromPath (const std::filesystem::path& path)
    {
        const auto u8 = path.u8string();
        return { reinterpret_cast<const char*> (u8.data()), u8.size() };
    }

    std::filesystem::path pathFromUtf8 (const std::string& utf8)
    {
        return std::filesystem::path (std::u8string (reinterpret_cast<const char8_t*> (utf8.data()), utf8.size()));
    }
}
