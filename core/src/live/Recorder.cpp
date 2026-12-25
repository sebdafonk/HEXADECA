#include <decatrack/core/live/Recorder.h>
#include <decatrack/core/voice/VoiceMath.h>

#include <algorithm>

namespace decatrack::live
{
    void Recorder::prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        declickSamples = std::max<std::int64_t> (1, voice::msToSamples (voice::kDeclickSeconds * 1000.0, sampleRate));
        action = Action::None;

        if (recording) // ce qui est enregistré est gardé
            finish();

        seam = seamLength = 0;
        live.sampleRate = sampleRate;
    }

    void Recorder::setBuffer (float* data, std::int64_t newCapacity) noexcept
    {
        if (data == buffer && newCapacity == capacity)
            return;

        buffer = data;
        capacity = data != nullptr ? newCapacity : 0;
        recording = false;
        action = Action::None;
        recorded = target = seam = seamLength = 0;
        live.channels[0] = buffer;
        live.channels[1] = buffer != nullptr ? buffer + capacity : nullptr;
        live.numFrames = 0;
        live.playable = false;
    }

    void Recorder::start (const RecorderSetup& setup) noexcept
    {
        action = Action::None;

        if (buffer == nullptr)
            return;

        recording = true;
        current = setup;
        fadeFrom = setup.lengthFrames > 0 ? std::min (setup.lengthFrames, capacity) : capacity;
        target = std::min (fadeFrom + std::max<std::int64_t> (setup.fadeOutFrames, 0), capacity);

        if (setup.fadeOutFrames > 0) // tampon trop court : le fondu reste entier
            fadeFrom = std::max<std::int64_t> (0, target - setup.fadeOutFrames);
        else
            fadeFrom = target;

        recorded = 0;
        seam = seamLength = 0;
        live.numFrames = target; // une note partie maintenant voit la durée prévue
        live.playable = true;
    }

    void Recorder::finish() noexcept
    {
        recording = false;
        live.numFrames = recorded;
        live.playable = recorded > 0;
        seam = 0;
        // Raccord seulement sans fondu : sinon les fondus règlent déjà les bords.
        seamLength = current.fadeInFrames <= 0 && current.fadeOutFrames <= 0 && recorded >= declickSamples ? declickSamples : 0;
    }

    void Recorder::startFadeOut() noexcept
    {
        if (current.fadeOutFrames <= 0 || recorded <= 0)
        {
            finish();
            return;
        }

        if (recorded >= fadeFrom) // fondu déjà en cours
            return;

        fadeFrom = recorded;
        target = std::min (recorded + current.fadeOutFrames, capacity);
        live.numFrames = target;

        if (target <= recorded)
            finish();
    }

    void Recorder::stop() noexcept
    {
        action = Action::None;

        if (recording)
            startFadeOut();
    }

    void Recorder::clear() noexcept
    {
        action = Action::None;
        recording = false;
        seam = seamLength = 0;
        recorded = 0;
        live.playable = false; // numFrames reste : les notes en cours lisent encore
    }

    int Recorder::internalSource() const noexcept
    {
        if (action == Action::Start)
            return armed.internalSource;

        return recording || seam < seamLength ? current.internalSource : 0; // raccord compris
    }

    std::int64_t Recorder::boundary (const LoopClock& clock) const noexcept
    {
        if (quant == model::LoopQuantize::Off || ! clock.playing)
            return clock.sample;

        return quantBoundary (clock, quant == model::LoopQuantize::Pattern, quantQuarters (quant, clock));
    }

    void Recorder::command (RecorderCommand command, const LoopClock& clock, model::LoopQuantize quantize,
                            const RecorderSetup& setup) noexcept
    {
        if (command == RecorderCommand::Clear)
        {
            clear();
            return;
        }

        if (command == RecorderCommand::Stop)
        {
            stop();
            return;
        }

        if (buffer == nullptr)
            return;

        if (command == RecorderCommand::Release)
        {
            if (action == Action::Start && armed.mode == model::RecTrigMode::Hold)
                action = Action::None; // relâchée avant la frontière
            else if (recording && current.mode == model::RecTrigMode::Hold)
            {
                action = Action::End;
                quant = quantize;
                actionAt = boundary (clock);
            }

            return;
        }

        if (action != Action::None) // même touche : annule l'action armée
        {
            action = Action::None;
            return;
        }

        if (recording && setup.mode == model::RecTrigMode::Hold)
            return; // seul le relâchement termine

        // ONE : un appui pendant l'enregistrement le relance.
        action = recording && setup.mode == model::RecTrigMode::One2 ? Action::End : Action::Start;
        quant = quantize;
        armed = setup;
        actionAt = boundary (clock);
    }

    void Recorder::transportMoved (const LoopClock& clock) noexcept
    {
        if (action != Action::None)
            actionAt = boundary (clock);
    }

    void Recorder::transportStopped() noexcept { stop(); }

    void Recorder::applyDue (std::int64_t now) noexcept
    {
        if (action == Action::None || actionAt > now + 1)
            return;

        if (action == Action::Start)
            start (armed);
        else
            stop();
    }

    void Recorder::process (std::int64_t firstSample, const float* inA, const float* inB, int numSamples,
                            const float* internalLeft, const float* internalRight,
                            const float* inC, const float* inD) noexcept
    {
        for (int i = 0; i < numSamples; ++i)
        {
            if (action != Action::None && firstSample + i >= actionAt)
                applyDue (firstSample + i);

            if (! recording && seam >= seamLength)
                continue;

            float left = 0.0f, right = 0.0f;

            const bool pairCD = model::inputPair (current.input) == 1;
            const float* const x = pairCD ? inC : inA;
            const float* const y = pairCD ? inD : inB;

            if (x != nullptr && y != nullptr)
                selectInput (current.input, x[i], y[i], left, right);

            if (current.internalSource > 0 && internalLeft != nullptr && internalRight != nullptr)
            {
                left += internalLeft[i];
                right += internalRight[i];
            }

            if (recording)
            {
                float gain = 1.0f;

                if (recorded < current.fadeInFrames)
                    gain = static_cast<float> (recorded) / static_cast<float> (current.fadeInFrames);

                if (recorded >= fadeFrom && target > fadeFrom)
                    gain *= static_cast<float> (target - recorded) / static_cast<float> (target - fadeFrom);

                buffer[recorded] = left * gain;
                buffer[capacity + recorded] = right * gain;

                if (++recorded >= target)
                    finish();
            }
            else // raccord : début du tampon <- suite de l'entrée
            {
                const auto w = static_cast<float> (seam) / static_cast<float> (seamLength);
                buffer[seam] = buffer[seam] * w + left * (1.0f - w);
                buffer[capacity + seam] = buffer[capacity + seam] * w + right * (1.0f - w);
                ++seam;
            }
        }
    }

    RecorderStatus Recorder::status() const noexcept
    {
        RecorderStatus s;
        s.recording = recording;
        s.armed = action != Action::None;
        s.filled = live.playable;
        s.frames = recording ? recorded : (live.playable ? live.numFrames : 0);
        s.target = recording ? target : 0;
        return s;
    }
}
