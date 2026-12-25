#include <decatrack/core/render/TestToneGenerator.h>
#include <decatrack/core/seq/TrigParams.h>

#include <algorithm>
#include <cmath>

namespace decatrack::render
{
    namespace
    {
        // 2^(n/12) pour n = 0..11.
        constexpr double kSemitones[12] = {
            1.0, 1.0594630943592953, 1.122462048309373, 1.189207115002721,
            1.2599210498948732, 1.3348398541700344, 1.4142135623730951, 1.4983070768766815,
            1.5874010519681994, 1.681792830507429, 1.7817974362806785, 1.887748625363387,
        };

        constexpr double kBaseFrequency = 220.0; // T1 = la 3, puis +2 demi-tons par piste
    }

    TestToneGenerator::TestToneGenerator (const model::Project& projectToPlay, TestToneSettings toneSettings)
        : project (projectToPlay), settings (toneSettings)
    {
        sequencer.setPattern (settings.bank, settings.pattern);
    }

    double TestToneGenerator::semitoneRatio (int semitones) noexcept
    {
        int octaves = semitones / 12;
        int rest = semitones % 12;

        if (rest < 0)
        {
            rest += 12;
            --octaves;
        }

        double ratio = kSemitones[rest];

        for (; octaves > 0; --octaves) ratio *= 2.0;
        for (; octaves < 0; ++octaves) ratio *= 0.5;

        return ratio;
    }

    double TestToneGenerator::trackFrequency (int track) noexcept
    {
        return kBaseFrequency * semitoneRatio (2 * track);
    }

    float TestToneGenerator::waveform (double phase) noexcept
    {
        // Deux paraboles : 16 p (0.5 - p) sur [0, 0.5), son opposé sur [0.5, 1). Crête 1 à p = 0.25.
        const double value = phase < 0.5 ? 16.0 * phase * (0.5 - phase)
                                         : -16.0 * (phase - 0.5) * (1.0 - phase);
        return static_cast<float> (value);
    }

    void TestToneGenerator::prepare (double newSampleRate, int, int)
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        noteLength = std::max<std::int64_t> (1, std::llround (settings.toneSeconds * sampleRate));
        noteCount = 0;
        voices = {};
        sequencer.reset();
    }

    void TestToneGenerator::onTrig (const seq::TrigEvent& event) noexcept
    {
        renderSegment (*currentOutput, position, event.offset);
        position = std::max (position, event.offset);

        const auto& step = *event.step;
        const auto& sound = *event.sound;
        const auto semitones = static_cast<int> (std::lround (seq::lockedOrBase (step, sound, model::ParamId::Pitch)));
        const float volume = seq::lockedOrBase (step, sound, model::ParamId::Volume);
        const float pan = seq::lockedOrBase (step, sound, model::ParamId::Pan);

        auto& voice = voices[static_cast<std::size_t> (event.track)];
        voice.active = true;
        voice.phase = 0.25; // départ à la crête
        voice.increment = trackFrequency (event.track) * semitoneRatio (semitones) / sampleRate;
        voice.level = settings.amplitude * volume;
        voice.gainLeft = pan > 0.0f ? 1.0f - pan : 1.0f;
        voice.gainRight = pan < 0.0f ? 1.0f + pan : 1.0f;
        voice.remaining = noteLength;
        ++noteCount;
    }

    void TestToneGenerator::renderSegment (const AudioBlockView& output, int start, int end) noexcept
    {
        if (start >= end)
            return;

        const bool hasMain = output.numChannels >= kChannelsPerBus;
        const auto lengthAsDouble = static_cast<double> (noteLength);

        for (int track = 0; track < kNumTracks; ++track)
        {
            auto& voice = voices[static_cast<std::size_t> (track)];

            if (! voice.active)
                continue;

            const int busChannel = trackOutputBus (track) * kChannelsPerBus;
            const bool hasBus = busChannel + 1 < output.numChannels;

            for (int i = start; i < end && voice.remaining > 0; ++i)
            {
                // Décroissance linéaire : ne dépend que du nombre d'échantillons restants.
                const auto envelope = static_cast<float> (static_cast<double> (voice.remaining) / lengthAsDouble);
                const float sample = waveform (voice.phase) * voice.level * envelope;
                const float left = sample * voice.gainLeft;
                const float right = sample * voice.gainRight;

                if (hasBus)
                {
                    output.channels[busChannel][i] += left;
                    output.channels[busChannel + 1][i] += right;
                }

                if (hasMain)
                {
                    output.channels[0][i] += left;
                    output.channels[1][i] += right;
                }

                voice.phase += voice.increment;

                if (voice.phase >= 1.0)
                    voice.phase -= 1.0;

                --voice.remaining;
            }

            voice.active = voice.remaining > 0;
        }
    }

    void TestToneGenerator::process (Transport& transport, const AudioBlockView& output) noexcept
    {
        currentOutput = &output;
        position = 0;
        sequencer.process (transport, project, *this);
        renderSegment (output, position, output.numSamples);
        currentOutput = nullptr;
    }
}
