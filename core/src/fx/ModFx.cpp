#include <decatrack/core/fx/FxKnobs.h>
#include <decatrack/core/fx/ModFx.h>
#include <decatrack/core/fx/Svf.h>

#include <algorithm>
#include <cmath>

namespace decatrack::fx
{
    namespace
    {
        constexpr double kMaxModDelayMs = 30.0 * 1.9 + 1.0; // DLY maximal du chorus, excursion comprise
        constexpr double kModDepth = 0.9;
        constexpr double kPhaserFeedback = 0.9;
        constexpr double kPi = 3.14159265358979323846;

        double advance (double phase, double increment) noexcept
        {
            phase += increment;
            return phase >= 1.0 ? phase - 1.0 : phase;
        }

        double wrap (double phase) noexcept { return phase >= 1.0 ? phase - 1.0 : phase; }
    }

    // ---- Chorus et flanger -------------------------------------------------------------------

    void ModDelayFx::prepare (double sampleRate)
    {
        const int frames = static_cast<int> (std::ceil (kMaxModDelayMs * sampleRate / 1000.0));
        lineL.prepare (frames);
        lineR.prepare (frames);
        reset();
    }

    void ModDelayFx::reset() noexcept
    {
        lineL.clear();
        lineR.clear();
        phase = 0.0;
    }

    void ModDelayFx::setKnobs (const FxKnobValues& k, const FxContext& context) noexcept
    {
        const double ms = flanger ? knobs::flangerDelayMs (k[2]) : knobs::chorusDelayMs (k[2]);
        base = ms * context.sampleRate / 1000.0;
        depth = std::clamp (k[0], 0.0, 1.0) * kModDepth;
        increment = knobs::modSpeedHz (k[1]) / context.sampleRate;
        feedback = knobs::modFeedback (k[3]);
        offset = 0.5 * std::clamp (k[4], 0.0, 1.0);
        mix = std::clamp (k[5], 0.0, 1.0);
    }

    void ModDelayFx::process (double& left, double& right) noexcept
    {
        const double readL = lineL.read (base * (1.0 + depth * sinCycle (phase)));
        const double readR = lineR.read (base * (1.0 + depth * sinCycle (wrap (phase + offset))));
        phase = advance (phase, increment);

        lineL.push (left + feedback * readL);
        lineR.push (right + feedback * readR);
        left = wetDry (left, readL, mix);
        right = wetDry (right, readR, mix);
    }

    // ---- Phaser ------------------------------------------------------------------------------

    double PhaserFx::Channel::process (double x, double g, double fb) noexcept
    {
        const double gain = g / (1.0 + g);
        double y = x + fb * last;

        for (auto& s : states)
        {
            const double v = (y - s) * gain;
            const double low = v + s;
            s = flush (low + v);
            y = 2.0 * low - y;
        }

        last = flush (y);
        return y;
    }

    void PhaserFx::prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        tail = static_cast<int> (0.05 * sampleRate);
        reset();
    }

    void PhaserFx::reset() noexcept
    {
        channelL = {};
        channelR = {};
        phase = 0.0;
    }

    void PhaserFx::setKnobs (const FxKnobValues& k, const FxContext& context) noexcept
    {
        depth = std::clamp (k[0], 0.0, 1.0) * knobs::kPhaserOctaves;
        increment = knobs::modSpeedHz (k[1]) / context.sampleRate;
        center = knobs::phaserCenterHz (k[2]);
        feedback = (2.0 * std::clamp (k[3], 0.0, 1.0) - 1.0) * kPhaserFeedback;
        offset = 0.5 * std::clamp (k[4], 0.0, 1.0);
        mix = std::clamp (k[5], 0.0, 1.0);
    }

    void PhaserFx::process (double& left, double& right) noexcept
    {
        const auto g = [this] (double p)
        {
            const double f = std::min (center * exp2Deterministic (depth * sinCycle (p)), kMaxFrequencyRatio * sampleRate);
            return deterministicTan (kPi * std::max (f, kMinFrequency) / sampleRate);
        };

        const double wetL = channelL.process (left, g (phase), feedback);
        const double wetR = channelR.process (right, g (wrap (phase + offset)), feedback);
        phase = advance (phase, increment);
        left = wetDry (left, wetL, mix);
        right = wetDry (right, wetR, mix);
    }
}
