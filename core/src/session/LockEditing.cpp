#include <decatrack/core/session/LockEditing.h>

namespace decatrack::session
{
    namespace
    {
        model::Step& editStep (model::Project& project, PatternRef ref, int track, int step)
        {
            return project.editPattern (ref.bank, ref.pattern).step (track, step);
        }

        void dropEmptyLockTrig (model::Step& step) noexcept
        {
            if (step.trig != model::TrigType::Lock || ! step.locks.empty())
                return;

            if (step.record) // le trig d'enregistrement (module 2.9) reste, avec sa condition
                step.trig = model::TrigType::None;
            else
                step = model::Step {}; // condition et micro-timing partent avec le trig (module 2.2)
        }
    }

    bool isValidLockTarget (int track, int step, model::ParamId id) noexcept
    {
        return track >= 0 && track < kNumTracks && step >= 0 && step < model::kMaxSteps
               && model::isValidParam (model::paramIndex (id));
    }

    float stepParamValue (const model::Project& project, PatternRef ref, int track, int step, model::ParamId id)
    {
        if (! isValidLockTarget (track, step, id))
            return 0.0f;

        const auto& pattern = project.pattern (ref.bank, ref.pattern);

        if (const auto* lock = pattern.step (track, step).findLock (id))
            return lock->value;

        return project.part (ref.bank, pattern.partIndex).track (track).param (id);
    }

    bool isLocked (const model::Project& project, PatternRef ref, int track, int step, model::ParamId id)
    {
        return isValidLockTarget (track, step, id)
               && project.pattern (ref.bank, ref.pattern).step (track, step).findLock (id) != nullptr;
    }

    bool hasLocks (const model::Project& project, PatternRef ref, int track, int step)
    {
        return isValidLockTarget (track, step, model::ParamId::Pitch)
               && ! project.pattern (ref.bank, ref.pattern).step (track, step).locks.empty();
    }

    bool setStepLock (model::Project& project, PatternRef ref, int track, int step, model::ParamId id, float value)
    {
        if (! isValidLockTarget (track, step, id))
            return false;

        auto& s = editStep (project, ref, track, step);
        s.setLock (id, value);

        if (s.trig == model::TrigType::None)
            s.trig = model::TrigType::Lock;

        return true;
    }

    bool clearStepLock (model::Project& project, PatternRef ref, int track, int step, model::ParamId id)
    {
        if (! isLocked (project, ref, track, step, id))
            return false;

        auto& s = editStep (project, ref, track, step);
        s.removeLock (id);
        dropEmptyLockTrig (s);
        return true;
    }

    bool clearStepLocks (model::Project& project, PatternRef ref, int track, int step)
    {
        if (! hasLocks (project, ref, track, step))
            return false;

        auto& s = editStep (project, ref, track, step);
        s.locks.clear();
        dropEmptyLockTrig (s);
        return true;
    }
}
