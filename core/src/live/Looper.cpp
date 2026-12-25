#include <decatrack/core/live/Looper.h>
#include <decatrack/core/voice/VoiceMath.h>

#include <algorithm>
#include <cmath>

// Looper : commandes, calage sur le transport et états ; lecture et écriture : LooperRender.cpp.
namespace decatrack::live
{
    double quantQuarters (model::LoopQuantize quantize, const LoopClock& clock) noexcept
    {
        switch (quantize)
        {
            case model::LoopQuantize::Sixteenth: return 0.25;
            case model::LoopQuantize::Beat:      return 1.0;
            case model::LoopQuantize::Bar:       return 4.0;
            case model::LoopQuantize::Pattern:   return clock.patternQuarters > 0.0 ? clock.patternQuarters : 4.0;
            case model::LoopQuantize::Off:       break;
        }

        return 0.0;
    }

    std::int64_t quantBoundary (const LoopClock& clock, bool pattern, double quarters) noexcept
    {
        const double start = pattern ? clock.patternStartQuarters : 0.0;
        const double length = pattern && clock.patternQuarters > 0.0 ? clock.patternQuarters : quarters;
        const double boundary = start + std::ceil ((clock.ppq (clock.sample) - start) / length - 1.0e-6) * length;
        const auto at = clock.anchorSample + std::llround ((boundary - clock.anchorPpq) * clock.samplesPerQuarter);
        return std::max<std::int64_t> (at, clock.sample);
    }

    void Looper::prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        declickSamples = std::max<std::int64_t> (1, voice::msToSamples (voice::kDeclickSeconds * 1000.0, sampleRate));
        step = 1.0 / static_cast<double> (declickSamples);
        action = Action::None;
        playGate = monitorGate = overdubGate = 0.0;
        monitorSnaps = true;
        written = -1;
        seam = declickSamples;
        fadeOutFrames = 0;
        doubleFrom = copied = 0;

        // Un enregistrement coupé par prepare est perdu ; une boucle finie est gardée.
        if (state == LooperState::Recording)
            reset();
    }

    void Looper::setBuffer (float* data, std::int64_t newCapacity) noexcept
    {
        if (data == buffer && newCapacity == capacity)
            return;

        buffer = data;
        capacity = data != nullptr ? newCapacity : 0;
        reset();
    }

    void Looper::reset() noexcept
    {
        state = LooperState::Empty;
        action = Action::None;
        recorded = frames = 0;
        freeCursor = 0.0;
        doubleFrom = copied = 0;
        fadeOutFrames = 0;
        playOnly = false;
        synced = byPattern = false;
        seam = declickSamples;
        written = -1;
        playGate = overdubGate = 0.0;
        position = 0.0;
    }

    Looper::Action Looper::actionFor (LooperCommand command) const noexcept
    {
        const bool record = command == LooperCommand::Record;
        const bool hold = settings.mode == model::RecTrigMode::Hold;

        switch (state)
        {
            case LooperState::Empty:       return record ? Action::StartRecord : Action::None;
            case LooperState::Recording:
                if (! record)
                    return Action::EndRecordPlay;

                return hold ? Action::None
                            : (settings.mode == model::RecTrigMode::One ? Action::StartRecord : Action::EndRecordOverdub);
            case LooperState::Playing:     return record ? Action::StartOverdub : Action::Stop;
            case LooperState::Overdubbing:
                if (! record)
                    return Action::EndOverdub;

                return hold || settings.gainOnly ? Action::None : Action::StartReplace;
            case LooperState::Replacing:   return record ? Action::StartOverdub : Action::EndOverdub;
            case LooperState::Stopped:     return record ? Action::StartRecord : Action::Play;
        }

        return Action::None;
    }

    // Fin d'un enregistrement calé : un nombre entier de divisions depuis son départ ; PTN : le
    // prochain début de pattern (les passages d'une chaîne n'ont pas tous la même longueur).
    std::int64_t Looper::recordEnd (const LoopClock& clock) const noexcept
    {
        const auto now = clock.sample;

        if (! synced || divisionSamples <= 0.0)
            return now;

        if (byPattern)
        {
            const auto at = quantBoundary (clock, true, division);
            return at > recordStart ? at : recordStart + std::llround (clock.patternQuarters * recordSpq);
        }

        const auto done = static_cast<double> (now - recordStart);
        const double count = std::max (1.0, std::ceil (done / divisionSamples - 1.0e-6));
        return std::max<std::int64_t> (now, recordStart + std::llround (count * divisionSamples));
    }

    void Looper::command (LooperCommand command, const LoopClock& clock) noexcept
    {
        if (command == LooperCommand::Clear)
        {
            // La porte se ferme en fondu : la longueur reste lisible pendant ce temps.
            state = LooperState::Empty;
            action = Action::None;
            recorded = 0;
            written = -1;
            seam = declickSamples;
            fadeOutFrames = 0;
            doubleFrom = copied = 0;
            return;
        }

        if (buffer == nullptr)
            return;

        if (command == LooperCommand::Release)
        {
            release (clock);
            return;
        }

        if (command == LooperCommand::Double)
        {
            doubleLoop();
            return;
        }

        // ONE avec une durée : PLAY pendant l'enregistrement ne l'écourte pas, il évite l'overdub.
        if (command == LooperCommand::Stop && state == LooperState::Recording && settings.mode == model::RecTrigMode::One
            && recordLength > 0 && action == Action::None)
        {
            playOnly = ! playOnly;
            return;
        }

        const auto next = actionFor (command);

        if (next == action || next == Action::None) // même touche : annule l'action armée
        {
            action = Action::None;
            return;
        }

        action = next;
        actionAt = clock.sample;

        if (next == Action::StartRecord)
        {
            if (const double quarters = quantQuarters (settings.quantize, clock); quarters > 0.0)
                actionAt = clock.playing ? quantBoundary (clock, settings.quantize == model::LoopQuantize::Pattern, quarters)
                                         : kWaiting;

            // Esclave d'un maître calé : départ en phase avec le début de sa boucle.
            if (master.present && master.synced && clock.playing && master.quarters > 0.0)
            {
                auto aligned = clock;
                aligned.patternStartQuarters = master.startQuarters;
                aligned.patternQuarters = master.quarters;
                actionAt = quantBoundary (aligned, true, master.quarters);
            }
        }
        else if (next == Action::EndRecordPlay || next == Action::EndRecordOverdub)
        {
            actionAt = recordEnd (clock);
        }
        else if (next == Action::Play || next == Action::Stop)
        {
            actionAt = playBoundary (clock);
        }
        else if (synced && clock.playing)
        {
            actionAt = quantBoundary (clock, byPattern, division);
        }
    }

    std::int64_t Looper::playBoundary (const LoopClock& clock) const noexcept
    {
        const auto quantize = settings.playQuantize;

        if (! synced || ! clock.playing || quantize == model::LoopQuantize::Off)
            return clock.sample;

        return quantBoundary (clock, quantize == model::LoopQuantize::Pattern, quantQuarters (quantize, clock));
    }

    void Looper::release (const LoopClock& clock) noexcept
    {
        if (settings.mode != model::RecTrigMode::Hold)
            return;

        if (action == Action::StartRecord || action == Action::StartOverdub)
        {
            action = Action::None; // relâchée avant la frontière
        }
        else if (state == LooperState::Recording)
        {
            action = Action::EndRecordPlay;
            actionAt = recordEnd (clock);
        }
        else if (state == LooperState::Overdubbing)
        {
            action = Action::EndOverdub;
            actionAt = synced && clock.playing ? quantBoundary (clock, byPattern, division) : clock.sample;
        }
    }

    // La boucle deux fois de suite ; la copie avance pendant la lecture (LooperRender.cpp).
    void Looper::doubleLoop() noexcept
    {
        if (! hasLoop() || copied < doubleFrom || frames <= 0 || 2 * frames > capacity)
            return;

        doubleFrom = frames;
        copied = 0;
        frames *= 2;
        loopQuarters *= 2.0;
    }

    LoopMaster Looper::asMaster() const noexcept
    {
        if (! hasLoop() || frames <= 0)
            return {};

        return { true, synced, startQuarters, loopQuarters, frames };
    }

    void Looper::transportMoved (const LoopClock& clock) noexcept
    {
        if (action == Action::StartRecord)
        {
            if (const double quarters = quantQuarters (settings.quantize, clock); quarters > 0.0)
                actionAt = quantBoundary (clock, settings.quantize == model::LoopQuantize::Pattern, quarters);
        }
        else if (action == Action::StartOverdub || action == Action::StartReplace || action == Action::EndOverdub
                 || action == Action::Play || action == Action::Stop)
        {
            actionAt = synced ? quantBoundary (clock, byPattern, division) : clock.sample;
        }
    }

    void Looper::transportStopped (const LoopClock& clock) noexcept
    {
        if (action == Action::StartOverdub || action == Action::StartReplace || action == Action::EndOverdub
            || action == Action::Play || action == Action::Stop)
            actionAt = clock.sample;

        // Un enregistrement calé se termine à sa prochaine frontière.
        if (state == LooperState::Recording && synced && action == Action::None)
        {
            action = Action::EndRecordPlay;
            actionAt = recordEnd (clock);
        }
    }

    void Looper::startRecording (const LoopClock& clock, std::int64_t now) noexcept
    {
        const double quarters = quantQuarters (settings.quantize, clock);
        state = LooperState::Recording;
        recorded = frames = 0;
        recordStart = now;
        synced = quarters > 0.0 && clock.playing;
        byPattern = synced && settings.quantize == model::LoopQuantize::Pattern;
        recordSpq = clock.samplesPerQuarter;
        division = synced ? quarters : 0.0;
        divisionSamples = synced ? quarters * clock.samplesPerQuarter : 0.0;
        startQuarters = clock.ppq (now);
        playGate = 0.0;
        written = -1;
        seam = declickSamples;
        fadeOutFrames = 0;
        doubleFrom = copied = 0;
        playOnly = false;
        lengthQuartersAsked = 0.0;
        recordLength = std::llround (settings.lengthQuarters * clock.samplesPerQuarter);

        if (master.present) // LEN : la durée vient de la boucle maître
        {
            recordLength = master.frames << settings.lengthShift;

            if (master.synced && synced)
                lengthQuartersAsked = master.quarters * static_cast<double> (1 << settings.lengthShift);
        }

        recordLength = std::min (recordLength, capacity);
    }

    void Looper::finishRecording (LooperState next, bool full, bool byLength) noexcept
    {
        frames = recorded;

        if (synced && byLength && ! full)
        {
            loopQuarters = lengthQuartersAsked > 0.0 ? lengthQuartersAsked
                                                     : std::floor (static_cast<double> (recorded) / recordSpq * 24.0 + 0.5) / 24.0;
            synced = loopQuarters > 0.0;
        }
        else if (synced && byPattern && ! full)
        {
            // La durée musicale de ce qui a été enregistré (au 1/24 de noire, comme la grille).
            loopQuarters = std::floor (static_cast<double> (recorded) / recordSpq * 24.0 + 0.5) / 24.0;
            synced = loopQuarters > 0.0;
        }
        else if (synced && divisionSamples > 0.0)
        {
            const auto done = static_cast<double> (recorded) / divisionSamples;
            const double count = full ? std::floor (done + 1.0e-6) : std::max (1.0, std::floor (done + 0.5));

            if (count >= 1.0)
            {
                frames = std::min<std::int64_t> (std::llround (count * divisionSamples), recorded);
                loopQuarters = count * division;
            }
            else
            {
                synced = false; // tampon plein avant la première frontière : boucle libre
            }
        }

        if (frames <= 0)
        {
            reset();
            return;
        }

        state = next;
        freeCursor = 0.0;
        written = -1;
        seam = 0;
        fadeOutFrames = settings.fadeOutFrames;
    }

    void Looper::apply (const LoopClock& clock, std::int64_t now) noexcept
    {
        const auto done = action;
        action = Action::None;

        switch (done)
        {
            case Action::StartRecord:   startRecording (clock, now); break;
            case Action::EndRecordPlay: finishRecording (LooperState::Playing, false, false); break;
            case Action::EndRecordOverdub: finishRecording (LooperState::Overdubbing, false, false); break;
            case Action::StartOverdub:  state = LooperState::Overdubbing; written = -1; break;
            case Action::StartReplace:  state = LooperState::Replacing; written = -1; break;
            case Action::EndOverdub:    state = LooperState::Playing; break;
            case Action::Play:          state = LooperState::Playing; freeCursor = 0.0; break;
            case Action::Stop:          state = LooperState::Stopped; break;
            case Action::None:          break;
        }
    }

    LooperStatus Looper::status() const noexcept
    {
        LooperStatus s;
        s.state = state;
        s.armed = action != Action::None;
        s.synced = synced && state != LooperState::Empty;
        s.quarters = s.synced && state != LooperState::Recording ? loopQuarters : 0.0;
        s.frames = state == LooperState::Recording ? recorded : (state == LooperState::Empty ? 0 : frames);
        s.position = frames > 0 && state != LooperState::Recording && state != LooperState::Empty
                         ? static_cast<float> (position / static_cast<double> (frames))
                         : 0.0f;
        s.backwards = movingBack && s.state != LooperState::Recording && s.state != LooperState::Empty;
        return s;
    }
}
