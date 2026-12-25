#include <decatrack/core/voice/AdsrEnvelope.h>
#include <decatrack/core/voice/VoiceMath.h>

#include <algorithm>

namespace decatrack::voice
{
    namespace
    {
        // ln ((1 + kCurve) / kCurve) = ln 101.
        constexpr double kCurveLog = 4.6151205168412594509;
        static_assert (AdsrEnvelope::kCurve == 0.01, "kCurveLog suppose kCurve = 0.01");
    }

    void AdsrEnvelope::reset() noexcept
    {
        current = Stage::Idle;
        level = 0.0;
        counter = 0;
    }

    void AdsrEnvelope::start (const Settings& newSettings, std::int64_t minSamples) noexcept
    {
        settings = newSettings;
        settings.sustain = std::clamp (settings.sustain, 0.0, 1.0);
        settings.attackSamples = std::max<std::int64_t> (settings.attackSamples, 0);
        settings.releaseSamples = std::max (settings.releaseSamples, minSamples);
        settings.decaySamples = settings.sustain < 1.0 ? std::max (settings.decaySamples, minSamples)
                                                       : std::max<std::int64_t> (settings.decaySamples, 0);

        if (settings.attackSamples > 0)
        {
            current = Stage::Attack;
            level = 0.0;
            counter = 0;
            return;
        }

        level = 1.0;
        enterDecayOrSustain();
    }

    void AdsrEnvelope::enterDecayOrSustain() noexcept
    {
        if (settings.sustain < 1.0 && settings.decaySamples > 0)
        {
            beginCurve (Stage::Decay, 1.0, settings.sustain, settings.decaySamples);
            return;
        }

        current = Stage::Sustain;
        level = settings.sustain;
    }

    void AdsrEnvelope::beginCurve (Stage stage, double from, double to, std::int64_t samples) noexcept
    {
        // Après n échantillons : level = to - kCurve (from - to) + (from - to)(1 + kCurve) c^n,
        // avec c^samples = kCurve / (1 + kCurve) : level vaut exactement « to » à n = samples.
        current = stage;
        level = from;
        endValue = to;
        counter = samples;
        curveTarget = to - kCurve * (from - to);
        coefficient = deterministicExp (-kCurveLog / static_cast<double> (samples));
    }

    void AdsrEnvelope::noteOff() noexcept
    {
        if (current == Stage::Idle || current == Stage::Release)
            return;

        beginCurve (Stage::Release, level, 0.0, std::max<std::int64_t> (settings.releaseSamples, 1));
    }

    void AdsrEnvelope::advance() noexcept
    {
        switch (current)
        {
            case Stage::Attack:
                if (++counter >= settings.attackSamples)
                {
                    level = 1.0;
                    enterDecayOrSustain();
                }
                else
                {
                    level = static_cast<double> (counter) / static_cast<double> (settings.attackSamples);
                }
                break;

            case Stage::Decay:
            case Stage::Release:
                if (--counter <= 0)
                {
                    level = endValue;

                    if (current == Stage::Release)
                        current = Stage::Idle;
                    else
                        current = Stage::Sustain;
                }
                else
                {
                    level = curveTarget + (level - curveTarget) * coefficient;
                }
                break;

            case Stage::Idle:
            case Stage::Sustain:
                break;
        }
    }
}
