#include <decatrack/core/session/OctaCompliance.h>

namespace decatrack::session
{
    std::vector<OctaViolation> octaViolations (const model::Project& project)
    {
        std::vector<OctaViolation> found;

        if (! project.octatrack)
            return found;

        for (int b = 0; b < model::kNumBanks; ++b)
            for (int p = 0; p < model::kPartsPerBank; ++p)
                for (int t = 0; t < kNumTracks; ++t)
                    if (const auto machine = project.part (b, p).track (t).machine; ! project.allowsMachine (t, machine))
                        found.push_back ({ b, p, t, machine });

        return found;
    }

    int blockedTrack (const model::Project& project, int bank, int part, const model::Part& incoming) noexcept
    {
        return model::isValidBank (bank) && model::isValidPartIndex (part)
                   ? blockedTrack (project, project.part (bank, part), incoming)
                   : -1;
    }

    int blockedTrack (const model::Project& project, const model::Part& current, const model::Part& incoming) noexcept
    {
        if (! project.octatrack)
            return -1;

        for (int t = 0; t < kNumTracks; ++t)
        {
            const auto machine = incoming.track (t).machine;

            if (! project.allowsMachine (t, machine) && machine != current.track (t).machine)
                return t;
        }

        return -1;
    }

    const char* lockedMessage (int track) noexcept
    {
        static_assert (model::kOctaAudioTracks == 8 && kNumTracks == 16, "textes a reecrire");
        return model::isOctaMidiTrack (track) ? "T9-T16 ARE MIDI TRACKS : AUDIO MACHINES ARE LOCKED"
                                              : "T1-T8 ARE AUDIO TRACKS : MIDI IS LOCKED";
    }

    model::MachineType reachableMachine (const model::Project& project, int track, model::MachineType current,
                                         model::MachineType wanted) noexcept
    {
        if (project.allowsMachine (track, wanted) || wanted == current)
            return wanted;

        const int from = static_cast<int> (current), to = static_cast<int> (wanted);
        const int last = static_cast<int> (model::MachineType::Midi), step = to > from ? 1 : -1;
        const auto allowed = [&] (int i) { return project.allowsMachine (track, static_cast<model::MachineType> (i)); };

        for (int i = to + step; i >= 0 && i <= last; i += step) // plus loin dans le même sens
            if (allowed (i))
                return static_cast<model::MachineType> (i);

        for (int i = to - step; i != from; i -= step) // sinon la dernière permise avant la demande
            if (allowed (i))
                return static_cast<model::MachineType> (i);

        return current;
    }

    MachineChange setTrackMachine (model::Project& project, PatternRef ref, int track, model::MachineType machine)
    {
        if (! model::isValidBank (ref.bank) || ! model::isValidPatternIndex (ref.pattern) || ! model::isValidTrack (track))
            return MachineChange::Unchanged;

        const int part = project.pattern (ref.bank, ref.pattern).partIndex;

        if (project.part (ref.bank, part).track (track).machine == machine)
            return MachineChange::Unchanged;

        if (! project.allowsMachine (track, machine))
            return MachineChange::Locked;

        project.editPart (ref.bank, part).track (track).machine = machine;
        return MachineChange::Changed;
    }
}
