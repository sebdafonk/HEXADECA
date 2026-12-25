#include <decatrack/core/session/NoteRecording.h>

#include <decatrack/core/session/LockEditing.h>
#include <decatrack/core/session/SlotEditing.h>

namespace decatrack::session
{
    bool applyRecordedNote (model::Project& project, const render::RecordedNote& note)
    {
        using model::ParamId;

        if (! model::isValidPatternId (note.patternId) || ! isValidLockTarget (note.track, note.step, ParamId::Pitch))
            return false;

        const PatternRef ref { model::bankOfId (note.patternId), model::patternOfId (note.patternId) };
        const auto& pattern = project.pattern (ref.bank, ref.pattern);
        const auto& sound = project.part (ref.bank, pattern.partIndex).track (note.track);
        const auto before = pattern.step (note.track, note.step);
        const bool midiInput = project.trackMidiInput (note.track);

        if (note.kind == render::RecordedNote::Kind::Length)
        {
            const bool longer = ! note.fromPads || note.value > sound.param (ParamId::Gate);

            if (before.trig != model::TrigType::Sample || (! longer && note.retrigCount <= 0))
                return false;

            if (longer)
                setStepLock (project, ref, note.track, note.step, ParamId::Gate, note.value);

            if (note.retrigCount > 0) // pad RETRIGS tenu
            {
                setStepLock (project, ref, note.track, note.step, ParamId::RetrigCount, static_cast<float> (note.retrigCount));
                setStepLock (project, ref, note.track, note.step, ParamId::RetrigTime,
                             model::clampParam (ParamId::RetrigTime, note.retrigSteps));
            }

            return ! (project.pattern (ref.bank, ref.pattern).step (note.track, note.step) == before);
        }

        const float pitch = note.fromPads ? model::clampParam (ParamId::Pitch, sound.param (ParamId::Pitch) + note.value)
                                          : note.value;
        auto& step = project.editPattern (ref.bank, ref.pattern).step (note.track, note.step);
        step.trig = model::TrigType::Sample;
        step.setMicroTiming (note.microTiming);
        step.removeLock (ParamId::Gate);
        step.removeLock (ParamId::RetrigCount);
        step.removeLock (ParamId::RetrigTime);

        if (note.param == ParamId::SampleLock)
            setSampleLock (project, ref, note.track, note.step, static_cast<int> (note.value));
        else
            setStepLock (project, ref, note.track, note.step, note.param,
                         note.param == ParamId::Pitch ? pitch : note.value);

        if (note.volume >= 0.0f)
            setStepLock (project, ref, note.track, note.step, ParamId::Volume, note.volume);
        else
            project.editPattern (ref.bank, ref.pattern).step (note.track, note.step).removeLock (ParamId::Volume);
        project.setTrackMidiInput (note.track, false);

        return midiInput || ! (project.pattern (ref.bank, ref.pattern).step (note.track, note.step) == before);
    }
}
