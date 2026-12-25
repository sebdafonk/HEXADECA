#include <decatrack/core/session/SampleAttributes.h>

#include <algorithm>
#include <cmath>

namespace decatrack::session
{
    namespace
    {
        float trimSpan (const model::SampleSetup& s) noexcept { return s.trimEnd - s.trimStart; }
        float loopSpan (const model::SampleSetup& s) noexcept { return s.trimEnd - (s.loopPoint >= 0.0f ? s.loopPoint : s.trimStart); }

        float barsOf (float span, double seconds, float bpm) noexcept
        {
            return bpm > 0.0f && seconds > 0.0 ? static_cast<float> (static_cast<double> (span) * seconds * static_cast<double> (bpm) / 240.0) : 0.0f;
        }

        void setBars (model::SampleSetup& setup, float span, float bars, double seconds) noexcept
        {
            if (! (bars > 0.0f) || ! (seconds > 0.0) || ! (span > 0.0f))
                return;

            const double bpm = static_cast<double> (bars) * 240.0 / (static_cast<double> (span) * seconds);
            setup.bpm = static_cast<float> (std::clamp (bpm, static_cast<double> (model::kMinSampleBpm), static_cast<double> (model::kMaxSampleBpm)));
        }
    }

    double sampleSeconds (std::int64_t numFrames, double sampleRate) noexcept
    {
        return numFrames > 0 && sampleRate > 0.0 ? static_cast<double> (numFrames) / sampleRate : 0.0;
    }

    float trimBars (const model::SampleSetup& setup, double seconds) noexcept { return barsOf (trimSpan (setup), seconds, setup.bpm); }
    float loopBars (const model::SampleSetup& setup, double seconds) noexcept { return barsOf (loopSpan (setup), seconds, setup.bpm); }

    void setTrimBars (model::SampleSetup& setup, float bars, double seconds) noexcept { setBars (setup, trimSpan (setup), bars, seconds); }
    void setLoopBars (model::SampleSetup& setup, float bars, double seconds) noexcept { setBars (setup, loopSpan (setup), bars, seconds); }

    void keepPriority (model::SampleSetup& after, const model::SampleSetup& before, TempoPriority priority, double seconds) noexcept
    {
        if (priority == TempoPriority::TrimLength)
            setTrimBars (after, trimBars (before, seconds), seconds);
        else if (priority == TempoPriority::LoopLength)
            setLoopBars (after, loopBars (before, seconds), seconds);
    }

    float guessTempo (std::int64_t numFrames, double sampleRate, const std::string& fileName) noexcept
    {
        // Dernier nombre entier du nom entre 40 et 300 (« Full Loop 115.wav »).
        float fromName = 0.0f;

        for (std::size_t i = 0; i < fileName.size();)
        {
            if (fileName[i] < '0' || fileName[i] > '9')
            {
                ++i;
                continue;
            }

            int value = 0;
            std::size_t digits = 0;

            while (i < fileName.size() && fileName[i] >= '0' && fileName[i] <= '9')
            {
                value = digits < 4 ? value * 10 + (fileName[i] - '0') : value;
                ++digits;
                ++i;
            }

            if (value >= 40 && value <= 300 && digits <= 3)
                fromName = static_cast<float> (value);
        }

        if (fromName > 0.0f)
            return fromName;

        const double seconds = sampleSeconds (numFrames, sampleRate);

        if (seconds < 1.0)
            return 0.0f;

        // Nombre de mesures en puissance de deux : un seul tempo tombe dans [85, 170[.
        for (double bars = 0.25; bars <= 1024.0; bars *= 2.0)
        {
            const double bpm = bars * 240.0 / seconds;

            if (bpm >= 85.0 && bpm < 170.0)
                return static_cast<float> (std::round (bpm * 100.0) / 100.0);
        }

        return 0.0f;
    }
}
