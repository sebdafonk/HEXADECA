#include <decatrack/core/voice/SampleVoice.h>
#include <decatrack/core/model/SampleSetup.h>

#include <algorithm>
#include <cmath>

namespace decatrack::voice
{
    // ------------------------------------------------------------------ préparation et note

    void SampleVoice::prepare (double hostSampleRate, sample::StaticStream* staticStream)
    {
        hostRate = hostSampleRate > 0.0 ? hostSampleRate : 48000.0;
        stream = staticStream;
        declickSamples = std::max<std::int64_t> (1, std::llround (kDeclickSeconds * hostRate));
        ring.assign (static_cast<std::size_t> (kMaxSampleChannels) * kRingFrames, 0.0f);
        grains.prepare (hostRate);
        active = false;
        fadeRemaining = -1;
        adsr.reset();
    }

    bool SampleVoice::start (const sample::SampleSlotTable& slots, SourceKind sourceKind, int sampleSlot,
                             const NoteParams& params) noexcept
    {
        if (active)
            stop();

        std::int64_t numFrames = 0;
        double fileRate = 0.0;
        const sample::StaticSample* staticSample = nullptr;

        if (sourceKind == SourceKind::Flex && isRecorderSlot (sampleSlot))
        {
            if (recorders != nullptr && recorders[recorderOfSlot (sampleSlot)].playable)
            {
                numFrames = recorders[recorderOfSlot (sampleSlot)].numFrames;
                fileRate = recorders[recorderOfSlot (sampleSlot)].sampleRate;
            }
        }
        else if (sourceKind == SourceKind::Flex)
        {
            if (const auto* data = slots.flexSample (sampleSlot))
            {
                numFrames = data->numFrames();
                fileRate = data->sampleRate();
            }
        }
        else if (stream != nullptr && (staticSample = slots.staticSample (sampleSlot)) != nullptr)
        {
            numFrames = staticSample->numFrames();
            fileRate = staticSample->sampleRate();
        }

        if (numFrames <= 0 || ! (fileRate > 0.0) || ! (params.rate > 0.0)) // rate 0 : rien à jouer
            return false;

        // Zone de base : le sample entier, ou la slice demandée ; start et length s'y appliquent.
        model::FrameZone base { 0, numFrames };

        const bool freeSlice = params.slice >= 0 && params.sliceEnd > 0.0f;

        if (freeSlice)
        {
            base.first = model::frameOfFraction (numFrames, params.sliceStart);
            base.length = model::frameOfFraction (numFrames, params.sliceEnd) - base.first;
        }
        else if (params.slice >= 0 && params.sliceCount >= 1)
        {
            base = model::sliceFrames (numFrames, params.sliceCount, params.slice);

            if (params.sliceSpan > 1) // jusqu'à la fin de la dernière slice demandée
            {
                const auto last = model::sliceFrames (numFrames, params.sliceCount,
                                                      std::min (params.slice + params.sliceSpan - 1, params.sliceCount - 1));
                base.length = last.first + last.length - base.first;
            }
        }
        else if (params.trimStart > 0.0 || params.trimEnd < 1.0) // trim du sample
        {
            base.first = model::frameOfFraction (numFrames, static_cast<float> (params.trimStart));
            base.length = std::max<std::int64_t> (model::frameOfFraction (numFrames, static_cast<float> (params.trimEnd)) - base.first, 0);
        }

        const double startFraction = std::clamp (params.start, 0.0, 1.0);
        const double lengthFraction = std::clamp (params.length, 0.0, 1.0);
        const auto baseFrames = static_cast<double> (base.length);
        const auto first = base.first + std::clamp<std::int64_t> (static_cast<std::int64_t> (std::floor (startFraction * baseFrames)), 0, base.length);
        const auto length = std::min<std::int64_t> (std::llround (lengthFraction * baseFrames), base.first + base.length - first);

        if (length <= 0)
            return false;

        kind = sourceKind;
        slot = sampleSlot;
        sourceFrames = numFrames;
        zone = { first, length, 0, params.loop, (freeSlice && params.reverse) != params.rateReverse, false };
        sliceGain = (freeSlice ? params.sliceGain : 1.0f) * params.sampleGain; // sampleGain 1 : inchangé

        if (const float loopPoint = freeSlice ? params.sliceLoop : params.loopPoint; loopPoint >= 0.0f && zone.loop)
        {
            const auto offset = std::clamp<std::int64_t> (model::frameOfFraction (numFrames, loopPoint) - first, 0, length - 1);

            if (! zone.reversed)
                zone.loopOffset = offset;
            else if (offset < length - 1) // à l'envers : de la fin au point de boucle, puis boucle (manuel 13.2.1)
            {
                zone.first += offset;
                zone.length -= offset;
            }
        }

        zone.pingPong = zone.loop && params.pingPong && zone.length - zone.loopOffset > 1;

        index = 0;
        fraction = 0.0;
        fileToHost = fileRate / hostRate;
        rate = std::clamp (params.rate, kMinRate, kMaxRate);
        pitchRate = std::clamp (params.pitchRate, kMinRate, kMaxRate);
        stretching = params.stretch;
        updateSteps (params.pitch);

        if (stretching)
        {
            grains.setBeat (hostRate, params.beat);
            grains.start (pitchStep);
        }
        pan = constantPowerPan (params.pan);
        volume = params.volume;
        rampRemaining = 0;
        live = { params.pitch, params.volume, params.pan };
        modulation = {};
        modulated = false;
        elapsed = 0;
        gate = params.gateSamples;
        fadeRemaining = -1;

        AdsrEnvelope::Settings env;
        env.attackSamples = msToSamples (params.attackMs, hostRate);
        env.decaySamples = msToSamples (params.decayMs, hostRate);
        env.sustain = params.sustain;
        env.releaseSamples = msToSamples (params.releaseMs, hostRate);
        adsr.start (env, declickSamples);

        if (kind == SourceKind::Static)
        {
            ringEnd = 0;
            stream->start (staticSample, zone);
        }

        active = true;
        return true;
    }

    void SampleVoice::applyLive (const LiveParams& params) noexcept
    {
        if (! active)
            return;

        live = params;
        applyTargets (declickSamples);
    }

    void SampleVoice::setModulation (const VoiceModulation& newModulation, std::int64_t rampSamples) noexcept
    {
        if (! active)
            return;

        modulation = newModulation;
        modulated = true;
        applyTargets (rampSamples);
    }

    void SampleVoice::applyTargets (std::int64_t rampSamples) noexcept
    {
        // Sans modulation : exactement les calculs d'avant le module 2.5 (rendus inchangés).
        const double pitch = modulated ? std::clamp (live.pitch + modulation.pitch, -kMaxModulatedPitch, kMaxModulatedPitch) : live.pitch;
        const float targetVolume = modulated ? std::clamp (live.volume + modulation.volume, 0.0f, 1.0f) : live.volume;
        const float targetPan = modulated ? std::clamp (live.pan + modulation.pan, -1.0f, 1.0f) : live.pan;

        updateSteps (pitch);
        volumeTarget = targetVolume;
        panTarget = constantPowerPan (targetPan);

        if (rampSamples <= 0)
        {
            volume = volumeTarget;
            pan = panTarget;
            rampRemaining = 0;
            return;
        }

        const auto n = static_cast<float> (rampSamples);
        volumeDelta = (volumeTarget - volume) / n;
        leftDelta = (panTarget.left - pan.left) / n;
        rightDelta = (panTarget.right - pan.right) / n;
        rampRemaining = rampSamples;
    }

    void SampleVoice::updateSteps (double pitch) noexcept
    {
        if (stretching)
        {
            step = fileToHost * rate;
            pitchStep = fileToHost * semitoneRatio (pitch) * pitchRate; // pitchRate = 1 : inchangé
            grains.setPitchStep (pitchStep);
        }
        else
        {
            step = fileToHost * semitoneRatio (pitch) * rate; // rate = 1 : produit exact, lecture inchangée
        }

        endFadeFrames = std::max (step * static_cast<double> (declickSamples), 1e-9);
    }

    void SampleVoice::stepRamp() noexcept
    {
        if (--rampRemaining > 0)
        {
            volume += volumeDelta;
            pan.left += leftDelta;
            pan.right += rightDelta;
            return;
        }

        volume = volumeTarget;
        pan = panTarget;
    }

    void SampleVoice::release() noexcept
    {
        if (active)
            adsr.noteOff();
    }

    void SampleVoice::fadeOut() noexcept
    {
        if (active && fadeRemaining < 0)
            fadeRemaining = declickSamples;
    }

    void SampleVoice::stop() noexcept
    {
        if (active && kind == SourceKind::Static && stream != nullptr)
            stream->stop();

        active = false;
        fadeRemaining = -1;
        adsr.reset();
    }
}
