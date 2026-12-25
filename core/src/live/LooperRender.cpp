#include <decatrack/core/live/Looper.h>
#include <decatrack/core/voice/VoiceMath.h>

#include <cmath>

// Looper : enregistrement, lecture et overdub, échantillon par échantillon.
namespace decatrack::live
{
    namespace
    {
        double slew (double value, double target, double step) noexcept
        {
            if (value < target)
                return target - value <= step ? target : value + step;

            return value - target <= step ? target : value - step;
        }

        std::int64_t wrap (std::int64_t index, std::int64_t length) noexcept
        {
            const auto i = index % length;
            return i < 0 ? i + length : i;
        }

        constexpr std::int64_t kMaxSkippedFrames = 8; // overdub : au-delà, c'est un saut
    }

    double Looper::positionAt (const LoopClock& clock, std::int64_t now) const noexcept
    {
        const auto length = static_cast<double> (frames);
        const bool pingPong = settings.direction == model::LoopDirectionMode::PingPong;
        const double cycle = pingPong ? 2.0 * length : length;
        double raw = freeCursor;

        if (synced)
            raw = (clock.ppq (now) - startQuarters) / loopQuarters * length * settings.pitchRatio;

        double at = raw - std::floor (raw / cycle) * cycle;

        if (const double nearest = std::floor (at + 0.5); std::fabs (at - nearest) < 1.0e-4)
            at = nearest; // au tempo de l'enregistrement : la trame exacte

        if (at >= cycle)
            at -= cycle;

        if (settings.direction == model::LoopDirectionMode::Reverse)
            at = at <= length - 1.0 ? length - 1.0 - at : 2.0 * length - 1.0 - at;
        else if (pingPong && at >= length)
            at = std::fmax (0.0, 2.0 * length - 1.0 - at);

        return at;
    }

    float Looper::sampleAt (int channel, std::int64_t frame) const noexcept
    {
        if (copied < doubleFrom && frame >= doubleFrom + copied)
            frame -= doubleFrom; // moitié pas encore recopiée

        return buffer[static_cast<std::size_t> (channel) * static_cast<std::size_t> (capacity) + static_cast<std::size_t> (frame)];
    }

    float Looper::read (int channel, double at) const noexcept
    {
        const auto index = static_cast<std::int64_t> (at);
        const auto t = static_cast<float> (at - static_cast<double> (index));

        if (t == 0.0f)
            return sampleAt (channel, wrap (index, frames));

        return voice::hermite (sampleAt (channel, wrap (index - 1, frames)), sampleAt (channel, wrap (index, frames)),
                               sampleAt (channel, wrap (index + 1, frames)), sampleAt (channel, wrap (index + 2, frames)), t);
    }

    void Looper::overdub (double at, float left, float right) noexcept
    {
        const auto index = wrap (static_cast<std::int64_t> (at + 0.5), frames);

        if (index == written)
            return;

        const auto gain = static_cast<float> (overdubGate);
        const float kept = state == LooperState::Replacing ? 0.0f : settings.feedback;
        const float keep = 1.0f - (1.0f - kept) * gain;
        const float incoming = settings.gainOnly ? 0.0f : gain;
        std::int64_t first = index;

        if (written >= 0 && wrap (index - written, frames) <= kMaxSkippedFrames) // lecture accélérée
            first = written + 1;

        for (auto i = first;; ++i)
        {
            const auto f = wrap (i, frames);
            buffer[f] = buffer[f] * keep + left * incoming;
            buffer[capacity + f] = buffer[capacity + f] * keep + right * incoming;

            if (f == index)
                break;
        }

        written = index;
    }

    void Looper::process (const LoopClock& clock, const float* inA, const float* inB,
                          float* outLeft, float* outRight, int numSamples) noexcept
    {
        for (int i = 0; i < numSamples; ++i)
        {
            const auto now = clock.sample + i;

            if (action != Action::None && actionAt != kWaiting && now >= actionAt)
                apply (clock, now);

            float inL = 0.0f, inR = 0.0f;

            if (inA != nullptr && inB != nullptr)
                selectInput (settings.input, inA[i], inB[i], inL, inR);

            const bool monitoring = settings.monitor == model::MonitorMode::On
                                    || (settings.monitor == model::MonitorMode::Auto && state != LooperState::Playing
                                        && state != LooperState::Stopped);
            const bool playable = frames > 0 && buffer != nullptr && (! synced || clock.playing);
            const bool writes = state == LooperState::Overdubbing || state == LooperState::Replacing;
            const bool audible = playable && (state == LooperState::Playing || writes);

            for (int k = 0; k < 8 && copied < doubleFrom; ++k, ++copied) // doublement de boucle
            {
                buffer[doubleFrom + copied] = buffer[copied];
                buffer[capacity + doubleFrom + copied] = buffer[capacity + copied];
            }

            if (monitorSnaps)
            {
                monitorGate = monitoring ? 1.0 : 0.0;
                monitorSnaps = false;
            }

            monitorGate = slew (monitorGate, monitoring ? 1.0 : 0.0, step);
            playGate = slew (playGate, audible ? 1.0 : 0.0, step);
            // PTCH différent de 0 : ni overdub ni remplacement.
            overdubGate = slew (overdubGate, audible && writes && settings.pitchRatio == 1.0 ? 1.0 : 0.0, step);

            const auto heard = static_cast<float> (monitorGate) * settings.monitorLevel;
            float left = inL * heard;
            float right = inR * heard;

            if (state == LooperState::Recording)
            {
                const float fade = recorded < settings.fadeInFrames
                                       ? static_cast<float> (recorded) / static_cast<float> (settings.fadeInFrames)
                                       : 1.0f;
                buffer[recorded] = inL * fade;
                buffer[capacity + recorded] = inR * fade;
                ++recorded;

                if (recorded >= capacity)
                {
                    action = Action::None;
                    finishRecording (LooperState::Playing, true, false);
                }
                else if (recordLength > 0 && recorded >= recordLength)
                {
                    // PLAY pressé avant la fin : lecture seule, même si la durée tombe avant sa frontière.
                    const bool overdubNext = settings.mode != model::RecTrigMode::Hold && ! playOnly && ! settings.gainOnly
                                             && action != Action::EndRecordPlay;
                    action = Action::None;
                    finishRecording (overdubNext ? LooperState::Overdubbing : LooperState::Playing, false, true);
                }
            }
            else if (frames > 0 && buffer != nullptr)
            {
                if (fadeOutFrames > 0) // FOUT : la suite de l'entrée, en fondu, sur le début de la boucle
                {
                    if (seam < fadeOutFrames && seam < frames)
                    {
                        const auto w = 1.0f - static_cast<float> (seam) / static_cast<float> (fadeOutFrames);
                        buffer[seam] += inL * w;
                        buffer[capacity + seam] += inR * w;
                        ++seam;
                    }
                }
                else if (seam < declickSamples && seam < frames) // raccord : début de boucle <- suite de l'entrée
                {
                    const auto w = static_cast<float> (seam) / static_cast<float> (declickSamples);
                    buffer[seam] = buffer[seam] * w + inL * (1.0f - w);
                    buffer[capacity + seam] = buffer[capacity + seam] * w + inR * (1.0f - w);
                    ++seam;
                }

                if (playGate > 0.0)
                {
                    const double previous = position;
                    position = positionAt (clock, now);

                    if (settings.direction == model::LoopDirectionMode::Reverse)
                        movingBack = true;
                    else if (settings.direction == model::LoopDirectionMode::PingPong)
                        movingBack = position != previous ? position < previous : movingBack;
                    else
                        movingBack = false;

                    const auto gate = static_cast<float> (playGate);
                    left += read (0, position) * gate;
                    right += read (1, position) * gate;

                    if (overdubGate > 0.0)
                        overdub (position, inL, inR);
                    else
                        written = -1;

                    freeCursor += settings.pitchRatio;
                    const double cycle = static_cast<double> (settings.direction == model::LoopDirectionMode::PingPong ? 2 * frames : frames);

                    while (freeCursor >= cycle)
                        freeCursor -= cycle;
                }
            }

            outLeft[i] = left;
            outRight[i] = right;
        }
    }
}
