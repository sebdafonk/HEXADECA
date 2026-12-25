#include <decatrack/core/render/Metronome.h>
#include <decatrack/core/voice/VoiceMath.h>

#include <algorithm>
#include <cmath>

namespace decatrack
{
    namespace
    {
        constexpr double kClickSeconds = 0.03;
        constexpr double kTwoPi = 6.283185307179586;
        constexpr int kBeatsPerBar = 4; // pré-compte : l'horloge interne est en 4/4
    }

    void Metronome::prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate;
        requested = false;
        total = elapsed = 0;
        lastBeat = INT64_MIN;
        position = -1;
    }

    void Metronome::setCountInBars (int newBars) noexcept
    {
        bars = std::clamp (newBars, 0, kMaxCountInBars);
    }

    int Metronome::countIn (bool playRequested, double bpm, int numSamples) noexcept
    {
        if (! playRequested)
        {
            requested = false;
            total = elapsed = 0;
            return 0;
        }

        if (! requested)
        {
            requested = true;
            samplesPerBeat = sampleRate * 60.0 / std::clamp (bpm, Transport::kMinBpm, Transport::kMaxBpm);
            total = std::llround (samplesPerBeat * bars * kBeatsPerBar);
            elapsed = 0;
        }

        return static_cast<int> (std::min<std::int64_t> (total - elapsed, numSamples));
    }

    int Metronome::countInBarsLeft() const noexcept
    {
        if (elapsed >= total)
            return 0;

        const auto perBar = samplesPerBeat * kBeatsPerBar;
        return static_cast<int> (std::ceil (static_cast<double> (total - elapsed) / perBar - 1.0e-6));
    }

    void Metronome::start (bool accent) noexcept
    {
        position = 0;
        frequency = accent ? 1500.0 : 1000.0;
        gain = accent ? 0.5f : 0.35f;
    }

    void Metronome::add (float* left, float* right, int from, int to) noexcept
    {
        const auto length = std::llround (kClickSeconds * sampleRate);

        for (int i = from; i < to && position >= 0; ++i)
        {
            const float envelope = 1.0f - static_cast<float> (position) / static_cast<float> (length);
            const double phase = kTwoPi * frequency * static_cast<double> (position) / sampleRate;
            const float sample = gain * envelope * static_cast<float> (voice::deterministicSin (phase));
            left[i] += sample;
            right[i] += sample;

            if (++position >= length)
                position = -1;
        }
    }

    void Metronome::render (const Transport& transport, float* left, float* right, int numSamples) noexcept
    {
        int done = 0;
        const auto click = [&] (int offset, bool accent)
        {
            add (left, right, done, offset);
            start (accent);
            done = offset;
        };

        if (elapsed < total)
        {
            auto beat = static_cast<std::int64_t> (std::floor (static_cast<double> (elapsed) / samplesPerBeat));

            for (;; ++beat)
            {
                const auto offset = std::llround (static_cast<double> (beat) * samplesPerBeat) - elapsed;

                if (offset >= numSamples || std::llround (static_cast<double> (beat) * samplesPerBeat) >= total)
                    break;

                if (offset >= 0)
                    click (static_cast<int> (offset), beat % kBeatsPerBar == 0);
            }

            elapsed += numSamples;
        }
        else if (enabled && transport.isPlaying())
        {
            if (transport.justStarted() || transport.jumped())
                lastBeat = INT64_MIN;

            const double beatQuarters = 4.0 / std::max (transport.getTimeSigDenominator(), 1);
            const int beatsPerBar = std::max (transport.getTimeSigNumerator(), 1);
            const double perSample = 1.0 / transport.getSamplesPerQuarter();
            const double from = transport.getBlockStartPpq();
            auto beat = static_cast<std::int64_t> (std::ceil ((from - perSample) / beatQuarters));

            for (;; ++beat)
            {
                const auto offset = std::llround ((static_cast<double> (beat) * beatQuarters - from)
                                                  * transport.getSamplesPerQuarter());

                if (offset >= numSamples)
                    break;

                if (beat == lastBeat)
                    continue;

                lastBeat = beat;
                const auto inBar = ((beat % beatsPerBar) + beatsPerBar) % beatsPerBar;
                click (static_cast<int> (std::max<long long> (offset, 0)), inBar == 0);
            }
        }

        add (left, right, done, numSamples);
    }
}
