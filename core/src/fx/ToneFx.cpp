#include <decatrack/core/fx/FxKnobs.h>
#include <decatrack/core/fx/ToneFx.h>

#include <cmath>

namespace decatrack::fx
{
    namespace
    {
        constexpr double kButterworthDamping = 1.4142135623730951; // Q 0.707
    }

    void DjEqFx::prepare (double sampleRate)
    {
        tail = static_cast<int> (sampleRate * 0.05) + 1; // quelques périodes de la coupure la plus basse
        reset();
    }

    void DjEqFx::reset() noexcept
    {
        channelL = {};
        channelR = {};
    }

    void DjEqFx::setKnobs (const FxKnobValues& knobs, const FxContext& context) noexcept
    {
        first.setCore (svfG (knobs::djLowHz (knobs[0]), context.sampleRate), kButterworthDamping);
        second.setCore (svfG (knobs::djHighHz (knobs[2]), context.sampleRate), kButterworthDamping);
        lowGain = knobs::djGain (knobs[3]);
        midGain = knobs::djGain (knobs[4]);
        highGain = knobs::djGain (knobs[5]);
    }

    double DjEqFx::processChannel (Channel& channel, double x) const noexcept
    {
        constexpr double k = kButterworthDamping;
        double v1 = 0.0, v2 = 0.0;

        channel.split.tick (first, x, v1, v2);
        const double lowOnce = v2;
        const double highOnce = x - k * v1 - v2;

        channel.low.tick (first, lowOnce, v1, v2);
        double low = v2;
        channel.high.tick (first, highOnce, v1, v2);
        const double rest = highOnce - k * v1 - v2;

        channel.align.tick (second, low, v1, v2);
        low -= 2.0 * k * v1;

        channel.split2.tick (second, rest, v1, v2);
        const double midOnce = v2;
        const double topOnce = rest - k * v1 - v2;

        channel.mid.tick (second, midOnce, v1, v2);
        const double mid = v2;
        channel.top.tick (second, topOnce, v1, v2);
        const double top = topOnce - k * v1 - v2;

        return lowGain * low + midGain * mid + highGain * top;
    }

    void DjEqFx::process (double& left, double& right) noexcept
    {
        left = processChannel (channelL, left);
        right = processChannel (channelR, right);
    }

    void CombFx::prepare (double sampleRate)
    {
        const double longest = sampleRate / knobs::combHz (0.0, 0.0);
        const int samples = static_cast<int> (longest) + 8;
        lineL.prepare (samples);
        lineR.prepare (samples);
        reset();
    }

    void CombFx::reset() noexcept
    {
        lineL.clear();
        lineR.clear();
        filterL.reset();
        filterR.reset();
    }

    void CombFx::setKnobs (const FxKnobValues& knobs, const FxContext& context) noexcept
    {
        damping = onePoleCoefficient (knobs::toneHz (knobs[2]), context.sampleRate);
        // Le passe-bas de la boucle retarde les graves de (1 - a) / a échantillons : retiré du retard.
        const double period = context.sampleRate / knobs::combHz (knobs[0], knobs[1]) - (1.0 - damping) / damping;
        delay = period < 2.0 ? 2.0 : period;
        feedback = knobs::combFeedback (knobs[3]);
        scale = std::sqrt (1.0 - feedback * feedback);
        mix = knobs[5];
    }

    double CombFx::processChannel (DelayLine& line, OnePole& filter, double x) const noexcept
    {
        const double y = x + feedback * filter.lowPass (line.read (delay), damping);
        line.push (y);
        return wetDry (x, y * scale, mix);
    }

    void CombFx::process (double& left, double& right) noexcept
    {
        left = processChannel (lineL, filterL, left);
        right = processChannel (lineR, filterR, right);
    }
}
