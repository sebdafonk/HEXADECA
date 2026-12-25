#include <decatrack/core/fx/FxSlot.h>
#include <decatrack/core/voice/VoiceMath.h>

#include <algorithm>
#include <cmath>

namespace decatrack::fx
{
    namespace
    {
        constexpr double kSleepMarginSeconds = 0.05;

        bool silent (double x) noexcept { return x > -FxSlot::kSilenceThreshold && x < FxSlot::kSilenceThreshold; }
    }

    void FxSlot::prepare (double sampleRate)
    {
        context.sampleRate = sampleRate > 0.0 ? sampleRate : 48000.0;
        context.samplesPerQuarter = context.sampleRate * 0.5; // 120 BPM jusqu'au premier setTempo
        rampSamples = static_cast<int> (std::max<std::int64_t> (1, voice::msToSamples (voice::kDeclickSeconds * 1000.0, context.sampleRate)));

        delay.prepare (context.sampleRate);
        reverb.prepare (context.sampleRate);
        chorus.prepare (context.sampleRate);
        phaser.prepare (context.sampleRate);
        flanger.prepare (context.sampleRate);
        comp.prepare (context.sampleRate);
        lofi.prepare (context.sampleRate);
        spatial.prepare (context.sampleRate);
        djEq.prepare (context.sampleRate);
        comb.prepare (context.sampleRate);
        reset();
    }

    void FxSlot::reset() noexcept
    {
        current = {};
        previous = FxType::Off;
        fade.reset (1.0f);
        sendRamp.reset (1.0f);

        for (int k = 0; k < kFxKnobs; ++k)
        {
            knobRamps[static_cast<std::size_t> (k)].reset (static_cast<float> (current.knobs[static_cast<std::size_t> (k)]));
            modRamps[static_cast<std::size_t> (k)].reset (0.0f);
        }

        modulated = false;
        applied = current.knobs;
        dirty = true;
        quiet = 0;
        sleeping = false;

        for (int t = 1; t < kNumFxTypes; ++t) // FILTER et EQ : rien à remettre
            resetType (static_cast<FxType> (t));
    }

    void FxSlot::set (const FxSlotSettings& settings, double send) noexcept
    {
        if (settings.type == current.type)
        {
            current.knobs = settings.knobs;
            sendRamp.setTarget (static_cast<float> (send), rampSamples);

            for (int k = 0; k < kFxKnobs; ++k)
                knobRamps[static_cast<std::size_t> (k)].setTarget (static_cast<float> (settings.knobs[static_cast<std::size_t> (k)]), rampSamples);

            return;
        }

        // Autre type : l'ancien garde ses coefficients et s'efface, le nouveau part d'un état vide
        // avec ses réglages tout de suite (pas de rampe depuis ceux de l'ancien type).
        previous = current.type;
        current = settings;
        resetType (current.type);
        sendRamp.reset (static_cast<float> (send)); // un delay neuf ne laisse rien passer de trop

        for (int k = 0; k < kFxKnobs; ++k)
            knobRamps[static_cast<std::size_t> (k)].reset (static_cast<float> (settings.knobs[static_cast<std::size_t> (k)]));

        fade.reset (0.0f);
        fade.setTarget (1.0f, rampSamples);
        dirty = true;
        quiet = 0;
        sleeping = false;
    }

    void FxSlot::setTempo (double samplesPerQuarter) noexcept
    {
        if (samplesPerQuarter > 0.0 && samplesPerQuarter != context.samplesPerQuarter)
        {
            context.samplesPerQuarter = samplesPerQuarter;
            dirty = true;
        }
    }

    void FxSlot::setModulation (const FxKnobValues& offsets, int modulationRamp) noexcept
    {
        modulated = true;

        for (int k = 0; k < kFxKnobs; ++k)
            modRamps[static_cast<std::size_t> (k)].setTarget (static_cast<float> (offsets[static_cast<std::size_t> (k)]), modulationRamp);
    }

    int FxSlot::tailOf (FxType type) const noexcept
    {
        switch (type)
        {
            case FxType::Delay:   return delay.tailSamples();
            case FxType::Reverb:  return reverb.tailSamples();
            case FxType::Chorus:  return chorus.tailSamples();
            case FxType::Phaser:  return phaser.tailSamples();
            case FxType::Flanger: return flanger.tailSamples();
            case FxType::Comp:    return comp.tailSamples();
            case FxType::Lofi:    return lofi.tailSamples();
            case FxType::Spatial: return spatial.tailSamples();
            case FxType::DjEq:    return djEq.tailSamples();
            case FxType::Comb:    return comb.tailSamples();
            case FxType::Off:     break;
        }

        return 0;
    }

    void FxSlot::resetType (FxType type) noexcept
    {
        switch (type)
        {
            case FxType::Delay:   delay.reset(); break;
            case FxType::Reverb:  reverb.reset(); break;
            case FxType::Chorus:  chorus.reset(); break;
            case FxType::Phaser:  phaser.reset(); break;
            case FxType::Flanger: flanger.reset(); break;
            case FxType::Comp:    comp.reset(); break;
            case FxType::Lofi:    lofi.reset(); break;
            case FxType::Spatial: spatial.reset(); break;
            case FxType::DjEq:    djEq.reset(); break;
            case FxType::Comb:    comb.reset(); break;
            case FxType::Off:     break;
        }
    }

    void FxSlot::processType (FxType type, double& left, double& right) noexcept
    {
        switch (type)
        {
            case FxType::Delay:   delay.process (left, right); break;
            case FxType::Reverb:  reverb.process (left, right); break;
            case FxType::Chorus:  chorus.process (left, right); break;
            case FxType::Phaser:  phaser.process (left, right); break;
            case FxType::Flanger: flanger.process (left, right); break;
            case FxType::Comp:    comp.process (left, right); break;
            case FxType::Lofi:    lofi.process (left, right); break;
            case FxType::Spatial: spatial.process (left, right); break;
            case FxType::DjEq:    djEq.process (left, right); break;
            case FxType::Comb:    comb.process (left, right); break;
            case FxType::Off:     break;
        }
    }

    void FxSlot::updateKnobs() noexcept
    {
        FxKnobValues values {};
        const double send = sendRamp.next();
        delay.setSend (send);
        reverb.setSend (send);

        for (int k = 0; k < kFxKnobs; ++k)
        {
            const auto i = static_cast<std::size_t> (k);
            double v = knobRamps[i].next();

            if (modulated)
                v += modRamps[i].next();

            values[i] = v < 0.0 ? 0.0 : (v > 1.0 ? 1.0 : v);
        }

        if (! dirty && values == applied)
            return;

        applied = values;
        dirty = false;

        switch (current.type)
        {
            case FxType::Delay:   delay.setKnobs (applied, context); break;
            case FxType::Reverb:  reverb.setKnobs (applied, context); break;
            case FxType::Chorus:  chorus.setKnobs (applied, context); break;
            case FxType::Phaser:  phaser.setKnobs (applied, context); break;
            case FxType::Flanger: flanger.setKnobs (applied, context); break;
            case FxType::Comp:    comp.setKnobs (applied, context); break;
            case FxType::Lofi:    lofi.setKnobs (applied, context); break;
            case FxType::Spatial: spatial.setKnobs (applied, context); break;
            case FxType::DjEq:    djEq.setKnobs (applied, context); break;
            case FxType::Comb:    comb.setKnobs (applied, context); break;
            case FxType::Off:     break;
        }

        sleepWindow = tailOf (current.type) + static_cast<int> (kSleepMarginSeconds * context.sampleRate);
    }

    void FxSlot::skip (int numSamples) noexcept
    {
        for (auto& ramp : knobRamps)
            ramp.skip (numSamples);

        for (auto& ramp : modRamps)
            ramp.skip (numSamples);

        fade.skip (numSamples);
        sendRamp.skip (numSamples);
    }

    void FxSlot::process (float* left, float* right, int numSamples) noexcept
    {
        for (int i = 0; i < numSamples; ++i)
        {
            if (isBypassed())
            {
                skip (numSamples - i);
                return;
            }

            if (sleeping)
            {
                int run = 0;

                while (i + run < numSamples && left[i + run] == 0.0f && right[i + run] == 0.0f)
                    ++run;

                skip (run);
                i += run;

                if (i >= numSamples)
                    return;

                sleeping = false; // entrée non nulle : réveil
                quiet = 0;
            }

            updateKnobs();
            const double inL = left[i];
            const double inR = right[i];
            double outL = inL, outR = inR;
            processType (current.type, outL, outR);

            if (fade.isRamping())
            {
                double oldL = inL, oldR = inR;
                processType (previous, oldL, oldR);
                const double t = fade.next();
                outL = oldL + (outL - oldL) * t;
                outR = oldR + (outR - oldR) * t;
            }

            left[i] = static_cast<float> (outL);
            right[i] = static_cast<float> (outR);

            if (inL == 0.0 && inR == 0.0 && silent (outL) && silent (outR) && ! fade.isRamping())
            {
                if (++quiet >= sleepWindow)
                {
                    sleeping = true;
                    quiet = 0;
                    resetType (current.type);
                    dirty = true;
                }
            }
            else
            {
                quiet = 0;
            }
        }
    }
}
