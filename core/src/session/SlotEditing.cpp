#include <decatrack/core/session/SampleSettingsFile.h>
#include <decatrack/core/session/SlotEditing.h>

#include <decatrack/core/seq/TrigParams.h>
#include <decatrack/core/session/LockEditing.h>

#include <utility>

namespace decatrack::session
{
    namespace
    {
        bool validRef (PatternRef ref) noexcept
        {
            return ref.bank >= 0 && ref.bank < model::kNumBanks && ref.pattern >= 0 && ref.pattern < model::kPatternsPerBank;
        }

        bool validSlot (int slot) noexcept { return model::isValidFlexSlot (slot); } // même borne en Static

        // Slot qu'une piste peut choisir : un recorder (module 2.9) seulement dans la liste Flex.
        bool choosable (int slot, bool streamed) noexcept { return validSlot (slot) || (! streamed && isRecorderSlot (slot)); }

        const model::TrackSound& soundOf (const model::Project& project, PatternRef ref, int track)
        {
            return project.part (ref.bank, project.pattern (ref.bank, ref.pattern).partIndex).track (track);
        }

        // Un verrou de sample désigne ce slot (quelle que soit la liste : ne sert qu'à ne pas
        // choisir ce slot comme « libre »).
        bool lockedSomewhere (const model::Project& project, int slot)
        {
            for (int b = 0; b < model::kNumBanks; ++b)
                for (int p = 0; p < model::kPatternsPerBank; ++p)
                    for (const auto& track : project.pattern (b, p).tracks)
                        for (const auto& step : track.steps)
                            if (const auto* lock = step.findLock (model::ParamId::SampleLock))
                                if (static_cast<int> (lock->value + 0.5f) == slot + 1)
                                    return true;

            return false;
        }

        bool referenced (const model::Project& project, bool streamed, int slot,
                         int ignoreBank, int ignorePart, int ignoreTrack)
        {
            // Une machine sans sample (module 2.10) garde son slot Flex pour le retour à FLEX.
            const auto uses = [slot, streamed] (const model::TrackSound& sound)
            {
                return (sound.machine == model::MachineType::Static) == streamed && sound.sampleSlot == slot;
            };

            for (int b = 0; b < model::kNumBanks; ++b)
                for (int p = 0; p < model::kPartsPerBank; ++p)
                {
                    const auto& part = project.part (b, p);
                    const auto& saved = project.banks[static_cast<std::size_t> (b)].savedParts[static_cast<std::size_t> (p)];

                    for (int t = 0; t < kNumTracks; ++t)
                    {
                        // La copie mémorisée garde ses samples : RELOAD Part les retrouve.
                        if (saved && uses ((*saved)->track (t)))
                            return true;

                        if (b == ignoreBank && p == ignorePart && t == ignoreTrack)
                            continue;

                        if (uses (part.track (t)))
                            return true;
                    }
                }

            return lockedSomewhere (project, slot);
        }

        int find (const model::Project& project, bool streamed, const std::string& file) noexcept
        {
            if (file.empty())
                return -1;

            for (int slot = 0; slot < kNumFlexSlots; ++slot)
                if (slotFile (project, streamed, slot) == file)
                    return slot;

            return -1;
        }

        int assignTo (model::Project& project, PatternRef ref, int track, const std::string& file, bool streamed)
        {
            const auto machine = streamed ? model::MachineType::Static : model::MachineType::Flex;

            // Mode Octatrack : un sample ne se charge pas sur une piste MIDI.
            if (! validRef (ref) || ! model::isValidTrack (track) || file.empty() || ! project.allowsMachine (track, machine))
                return -1;

            const auto& before = soundOf (project, ref, track);
            const bool sameList = (before.machine == model::MachineType::Static) == streamed;
            const int previous = sameList ? before.sampleSlot : -1;

            int slot = find (project, streamed, file);

            if (slot < 0 && validSlot (previous) && slotFile (project, streamed, previous).empty())
                slot = previous;

            for (int s = 0; slot < 0 && s < kNumFlexSlots; ++s)
                if (slotFile (project, streamed, s).empty() && ! referenced (project, streamed, s, -1, -1, -1))
                    slot = s;

            if (slot < 0)
                return -1;

            setSlotFile (project, streamed, slot, file);

            if (before.machine != machine || before.sampleSlot != slot)
            {
                auto& sound = project.editPart (ref.bank, project.pattern (ref.bank, ref.pattern).partIndex).track (track);
                sound.machine = machine;
                sound.sampleSlot = slot;
            }

            return slot;
        }
    }

    static_assert (kNumFlexSlots == kNumStaticSlots);

    const std::string& slotFile (const model::Project& project, bool streamed, int slot) noexcept
    {
        return streamed ? project.staticSample (slot) : project.flexSample (slot);
    }

    void setSlotFile (model::Project& project, bool streamed, int slot, std::string file)
    {
        const bool changed = slotFile (project, streamed, slot) != file;
        const auto name = file;

        if (streamed)
            project.setStaticSample (slot, std::move (file));
        else
            project.setFlexSample (slot, std::move (file));

        // Un nouveau fichier arrive avec ses réglages (.ot) ou son tempo deviné.
        if (changed && ! name.empty())
            project.setSampleSetup (streamed ? model::MachineType::Static : model::MachineType::Flex, slot, initialSampleSetup (name));
    }

    bool sampleSlotReferenced (const model::Project& project, bool streamed, int slot)
    {
        return referenced (project, streamed, slot, -1, -1, -1);
    }

    bool flexSlotReferenced (const model::Project& project, int slot, int ignoreBank, int ignorePart, int ignoreTrack)
    {
        return referenced (project, false, slot, ignoreBank, ignorePart, ignoreTrack);
    }

    int findFlexSlot (const model::Project& project, const std::string& file) { return find (project, false, file); }

    int assignFlexSample (model::Project& project, PatternRef ref, int track, const std::string& file)
    {
        return assignTo (project, ref, track, file, false);
    }

    int assignSample (model::Project& project, PatternRef ref, int track, const std::string& file)
    {
        return assignTo (project, ref, track, file, usesStaticList (project, ref, track));
    }

    bool usesStaticList (const model::Project& project, PatternRef ref, int track)
    {
        return validRef (ref) && model::isValidTrack (track)
               && soundOf (project, ref, track).machine == model::MachineType::Static;
    }

    int trackSlot (const model::Project& project, PatternRef ref, int track)
    {
        return validRef (ref) && model::isValidTrack (track) ? soundOf (project, ref, track).sampleSlot : -1;
    }

    int stepSlot (const model::Project& project, PatternRef ref, int track, int step)
    {
        if (! validRef (ref) || ! model::isValidTrack (track) || step < 0 || step >= model::kMaxSteps)
            return trackSlot (project, ref, track);

        return seq::sampleSlot (project.pattern (ref.bank, ref.pattern).step (track, step), soundOf (project, ref, track));
    }

    bool setTrackSlot (model::Project& project, PatternRef ref, int track, int slot)
    {
        if (! validRef (ref) || ! model::isValidTrack (track) || ! choosable (slot, usesStaticList (project, ref, track)))
            return false;

        const auto& before = soundOf (project, ref, track);
        const auto machine = model::isLiveMachine (before.machine) ? model::MachineType::Flex : before.machine;

        if (before.machine == machine && before.sampleSlot == slot)
            return false;

        auto& sound = project.editPart (ref.bank, project.pattern (ref.bank, ref.pattern).partIndex).track (track);
        sound.machine = machine;
        sound.sampleSlot = slot;
        return true;
    }

    bool setSampleLock (model::Project& project, PatternRef ref, int track, int step, int slot)
    {
        if (! isValidLockTarget (track, step, model::ParamId::SampleLock) || ! validRef (ref)
            || ! choosable (slot, usesStaticList (project, ref, track)))
            return false;

        if (slot == trackSlot (project, ref, track))
            return clearStepLock (project, ref, track, step, model::ParamId::SampleLock);

        if (project.pattern (ref.bank, ref.pattern).step (track, step).trig != model::TrigType::Sample)
            project.editPattern (ref.bank, ref.pattern).step (track, step).trig = model::TrigType::Sample;

        return setStepLock (project, ref, track, step, model::ParamId::SampleLock, static_cast<float> (slot + 1));
    }
}
