#include <decatrack/core/fx/FxKnobs.h>
#include <decatrack/core/fx/Svf.h>
#include <decatrack/core/fx/TimeFx.h>
#include <decatrack/core/voice/VoiceMath.h>

#include <algorithm>
#include <cmath>

namespace decatrack::fx
{
    namespace
    {
        constexpr double kDelaySmoothingSeconds = 0.05;

        // Longueurs des lignes de la reverb (ms) : nombres sans diviseur commun simple, pour une
        // densité d'échos régulière.
        constexpr double kLineMs[ReverbFx::kReverbLines] = { 31.7, 37.3, 41.9, 46.1, 53.7, 59.3, 67.1, 73.9 };
        constexpr double kDiffuserMs1 = 4.7;
        constexpr double kDiffuserMs2 = 1.9;
        constexpr double kDiffusion = 0.6;
        constexpr double kMaxPreDelayMs = 250.0;
        constexpr double kHadamardScale = 0.35355339059327376220; // 1 / sqrt 8
        constexpr double kReverbOutput = 0.6;

        int msToFrames (double ms, double sampleRate) noexcept
        {
            return std::max (2, static_cast<int> (std::floor (ms * sampleRate / 1000.0 + 0.5)));
        }
    }

    // ---- Delay -------------------------------------------------------------------------------

    void DelayFx::prepare (double sampleRate)
    {
        const int frames = static_cast<int> (std::ceil (knobs::kMaxDelaySeconds * sampleRate));
        lineL.prepare (frames);
        lineR.prepare (frames);
        timeCoefficient = smoothingCoefficient (kDelaySmoothingSeconds, sampleRate);
        seamFrames = msToFrames (voice::kDeclickSeconds * 1000.0, sampleRate);
        holdStep = 1.0 / seamFrames;
        reset();
    }

    void DelayFx::reset() noexcept
    {
        lineL.clear();
        lineR.clear();
        toneL.reset();
        toneR.reset();
        fresh = true;
        hold = 0.0;
        phase = 0;
    }

    void DelayFx::setKnobs (const FxKnobValues& k, const FxContext& context) noexcept
    {
        const double samples = knobs::delaySync (k[3])
                                 ? knobs::delayDivisionQuarters (knobs::delayDivision (k[0])) * context.samplesPerQuarter
                                 : knobs::delayFreeMs (k[0]) * context.sampleRate / 1000.0;
        target = std::clamp (samples, 2.0, static_cast<double> (lineL.maxDelay()));
        feedback = knobs::delayFeedback (k[1]);
        toneCoefficient = onePoleCoefficient (knobs::toneHz (k[2]), context.sampleRate);
        quarterSamples = context.samplesPerQuarter;
        ping = std::clamp (k[4], 0.0, 1.0);
        mix = std::clamp (k[5], 0.0, 1.0);

        if (fresh)
        {
            time = target;
            fresh = false;
        }
    }

    void DelayFx::process (double& left, double& right) noexcept
    {
        time += (target - time) * timeCoefficient;

        // Boucle gelée : la dernière période (entière) de la ligne figée, rejouée dans l'ordre.
        const bool freezing = frozen || hold > 0.0;
        int period = 0;
        double loopL = 0.0, loopR = 0.0;

        if (freezing)
        {
            const double wanted = loopLength > 0.0 ? loopLength * quarterSamples : target;
            period = std::min (std::max (2, static_cast<int> (std::floor (wanted + 0.5))), lineL.maxDelay());

            if (hold <= 0.0 || phase >= period)
                phase = 0;

            loopL = lineL.at (period - phase);
            loopR = lineR.at (period - phase);
        }

        const double echoL = lineL.read (time);
        const double echoR = lineR.read (time);

        const double straight = 1.0 - ping;
        const double inL = send * (left * (1.0 - 0.5 * ping) + right * 0.5 * ping);
        const double inR = send * (right * straight);
        const double backL = feedback * (straight * echoL + ping * echoR);
        const double backR = feedback * (straight * echoR + ping * echoL);

        if (! frozen) // gelée, la ligne ne bouge plus : la boucle ne s'use pas
        {
            lineL.push (toneL.lowPass (inL + backL, toneCoefficient));
            lineR.push (toneR.lowPass (inR + backR, toneCoefficient));
        }

        left = wetDry (left, echoL, mix);
        right = wetDry (right, echoR, mix);

        if (freezing)
        {
            hold = frozen ? std::min (1.0, hold + holdStep) : std::max (0.0, hold - holdStep);

            const int fade = std::min (seamFrames, period / 8);
            const int edge = std::min (phase + 1, period - phase);
            const double gain = edge < fade ? static_cast<double> (edge) / fade : 1.0;

            left += (loopL * gain - left) * hold;
            right += (loopR * gain - right) * hold;

            if (++phase >= period) // fin du tour : une autre longueur repartira du début
                phase = 0;
        }
    }

    // ---- Reverb ------------------------------------------------------------------------------

    void ReverbFx::prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;

        for (int i = 0; i < kReverbLines; ++i)
        {
            lengths[static_cast<std::size_t> (i)] = msToFrames (kLineMs[i], sampleRate);
            lines[static_cast<std::size_t> (i)].prepare (lengths[static_cast<std::size_t> (i)]);
        }

        diffuserLength1 = msToFrames (kDiffuserMs1, sampleRate);
        diffuserLength2 = msToFrames (kDiffuserMs2, sampleRate);
        diffuser1.prepare (diffuserLength1);
        diffuser2.prepare (diffuserLength2);
        const int pre = msToFrames (kMaxPreDelayMs, sampleRate);
        preDelay.prepare (pre);
        tail = 2 * (lengths[kReverbLines - 1] + diffuserLength1 + diffuserLength2) + pre;
        reset();
    }

    void ReverbFx::reset() noexcept
    {
        for (auto& line : lines)
            line.clear();

        for (auto& filter : damping)
            filter.reset();

        preDelay.clear();
        diffuser1.clear();
        diffuser2.clear();
        lowCut.reset();
    }

    void ReverbFx::setKnobs (const FxKnobValues& k, const FxContext& context) noexcept
    {
        // Gain de la ligne i : -60 dB après DCAY secondes, soit -60 x longueur / (DCAY x fs) dB par passage.
        const double decay = knobs::reverbDecaySeconds (k[0]) * context.sampleRate;

        for (int i = 0; i < kReverbLines; ++i)
            gains[static_cast<std::size_t> (i)] = dbToGain (-60.0 * static_cast<double> (lengths[static_cast<std::size_t> (i)]) / decay);

        preSamples = std::max (2.0, knobs::reverbPreDelayMs (k[1]) * context.sampleRate / 1000.0);
        dampCoefficient = onePoleCoefficient (knobs::reverbDampHz (k[2]), context.sampleRate);
        lowCutCoefficient = onePoleCoefficient (knobs::reverbLowCutHz (k[3]), context.sampleRate);
        width = std::clamp (k[4], 0.0, 1.0);
        mix = std::clamp (k[5], 0.0, 1.0);
    }

    double ReverbFx::diffuse (DelayLine& line, int length, double x) noexcept
    {
        const double delayed = line.at (length);
        const double y = delayed - kDiffusion * x;
        line.push (x + kDiffusion * y);
        return y;
    }

    void ReverbFx::process (double& left, double& right) noexcept
    {
        preDelay.push (send * 0.5 * (left + right));
        const double pre = preDelay.read (preSamples);
        const double low = lowCut.lowPass (pre, lowCutCoefficient);
        const double input = diffuse (diffuser2, diffuserLength2, diffuse (diffuser1, diffuserLength1, pre - low));

        std::array<double, kReverbLines> v {};

        for (int i = 0; i < kReverbLines; ++i)
        {
            const auto s = static_cast<std::size_t> (i);
            v[s] = damping[s].lowPass (lines[s].at (lengths[s]), dampCoefficient);
        }

        const double wetL = (v[0] + v[2] + v[4] + v[6]) * kReverbOutput;
        const double wetR = (v[1] + v[3] + v[5] + v[7]) * kReverbOutput;

        // Hadamard 8 x 8 (trois étages de papillons), normalisée : énergie conservée.
        for (int span = 1; span < kReverbLines; span *= 2)
            for (int i = 0; i < kReverbLines; i += 2 * span)
                for (int j = i; j < i + span; ++j)
                {
                    const double a = v[static_cast<std::size_t> (j)];
                    const double b = v[static_cast<std::size_t> (j + span)];
                    v[static_cast<std::size_t> (j)] = a + b;
                    v[static_cast<std::size_t> (j + span)] = a - b;
                }

        for (int i = 0; i < kReverbLines; ++i)
        {
            const auto s = static_cast<std::size_t> (i);
            const double sign = (i & 1) != 0 ? -1.0 : 1.0;
            lines[s].push (v[s] * kHadamardScale * gains[s] + sign * input);
        }

        const double mid = 0.5 * (wetL + wetR);
        const double side = 0.5 * (wetL - wetR) * width;
        left = wetDry (left, mid + side, mix);
        right = wetDry (right, mid - side, mix);
    }
}
