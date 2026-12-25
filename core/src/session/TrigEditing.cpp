#include <decatrack/core/session/TrigEditing.h>

#include <algorithm>

namespace decatrack::session
{
    namespace
    {
        bool validTarget (PatternRef ref, int track, int step) noexcept
        {
            return model::isValidBank (ref.bank) && model::isValidPatternIndex (ref.pattern)
                   && model::isValidTrack (track) && model::isValidStep (step);
        }

        const model::Step* findStep (const model::Project& project, PatternRef ref, int track, int step)
        {
            return validTarget (ref, track, step) ? &project.pattern (ref.bank, ref.pattern).step (track, step) : nullptr;
        }
    }

    model::TrigCondition stepCondition (const model::Project& project, PatternRef ref, int track, int step)
    {
        const auto* s = findStep (project, ref, track, step);
        return s != nullptr ? s->condition : model::TrigCondition {};
    }

    int stepMicroTiming (const model::Project& project, PatternRef ref, int track, int step)
    {
        const auto* s = findStep (project, ref, track, step);
        return s != nullptr ? s->microTiming : 0;
    }

    bool hasRecordTrig (const model::Project& project, PatternRef ref, int track, int step)
    {
        const auto* s = findStep (project, ref, track, step);
        return s != nullptr && s->record;
    }

    bool toggleRecordTrig (model::Project& project, PatternRef ref, int track, int step)
    {
        if (findStep (project, ref, track, step) == nullptr)
            return false;

        auto& s = project.editPattern (ref.bank, ref.pattern).step (track, step);
        s.record = ! s.record;
        s.recordOneShot = false;

        if (! s.isActive()) // plus rien à jouer : condition et micro-timing s'en vont
        {
            s.condition = {};
            s.microTiming = 0;
        }

        return s.record;
    }

    bool setStepTrigType (model::Project& project, PatternRef ref, int track, int step, model::TrigType type)
    {
        const auto* s = findStep (project, ref, track, step);

        if (s == nullptr || ! s->hasTrig() || s->trig == type || type == model::TrigType::None
            || (type == model::TrigType::Lock && s->locks.empty()))
            return false;

        auto& target = project.editPattern (ref.bank, ref.pattern).step (track, step);
        target.trig = type;

        if (type != model::TrigType::Sample)
            target.oneShot = false;

        return true;
    }

    bool setStepOneShot (model::Project& project, PatternRef ref, int track, int step, bool record, bool once)
    {
        const auto* s = findStep (project, ref, track, step);

        if (s == nullptr || (record ? ! s->record : s->trig != model::TrigType::Sample)
            || (record ? s->recordOneShot : s->oneShot) == once)
            return false;

        auto& target = project.editPattern (ref.bank, ref.pattern).step (track, step);
        (record ? target.recordOneShot : target.oneShot) = once;
        return true;
    }

    bool setStepCondition (model::Project& project, PatternRef ref, int track, int step, model::TrigCondition condition)
    {
        const auto* s = findStep (project, ref, track, step);
        condition = model::makeCondition (static_cast<int> (condition.type), condition.a, condition.b);

        if (s == nullptr || ! s->isActive() || s->condition == condition)
            return false;

        project.editPattern (ref.bank, ref.pattern).step (track, step).condition = condition;
        return true;
    }

    bool setStepSlide (model::Project& project, PatternRef ref, int track, int step, bool slide)
    {
        const auto* s = findStep (project, ref, track, step);

        if (s == nullptr || ! s->hasTrig() || s->slide == slide)
            return false;

        project.editPattern (ref.bank, ref.pattern).step (track, step).slide = slide;
        return true;
    }

    bool setStepMicroTiming (model::Project& project, PatternRef ref, int track, int step, int microTiming)
    {
        const auto* s = findStep (project, ref, track, step);
        microTiming = std::clamp (microTiming, model::kMinMicroTiming, model::kMaxMicroTiming);

        if (s == nullptr || ! s->isActive() || s->microTiming == microTiming)
            return false;

        project.editPattern (ref.bank, ref.pattern).step (track, step).setMicroTiming (microTiming);
        return true;
    }

    model::TrigCondition stepConditionChoice (model::TrigCondition current, int delta) noexcept
    {
        const int index = std::clamp (model::conditionChoiceIndex (current) + delta, 0, model::numConditionChoices() - 1);
        return model::conditionChoice (index);
    }

    std::string formatCondition (model::TrigCondition condition)
    {
        char buffer[16] {};
        return std::string ("COND ") + model::conditionName (condition, buffer, static_cast<int> (sizeof (buffer)));
    }

    std::string formatMicroTiming (int microTiming)
    {
        if (microTiming == 0)
            return "UTIME 0";

        return std::string ("UTIME ") + (microTiming > 0 ? "+" : "") + std::to_string (microTiming)
               + "/" + std::to_string (model::kMicroTimingDivisions);
    }
}
