#include <decatrack/core/render/SamplerProcessor.h>

#include <algorithm>
#include <cmath>

// TRIG QUANT du sample (attribut QUANTIZED TRIG, 2026-12-19) : une note jouée à la main (pad, clavier
// MIDI, MIDI IN) part sur la prochaine frontière du calage du sample au lieu de partir tout de suite.
// Le séquenceur n'est jamais calé. Transport arrêté : départ immédiat.
namespace decatrack::render
{
    bool SamplerProcessor::deferManual (int track, const model::TrackSound& sound, int slot, int offset,
                                        const DeferredStart& start) noexcept
    {
        if (startingDeferred || model::isLiveMachine (sound.machine))
            return false;

        const int quant = project->sampleSetup (sound.machine, slot).trigQuant;

        if (quant == model::kTrigQuantDirect)
            return false;

        auto clock = loopClock (blockClock + offset, false);
        clock.sample = blockClock + offset;

        if (! clock.playing)
            return false;

        std::int64_t at = clock.sample;

        if (quant == model::kTrigQuantPattern)
        {
            at = live::quantBoundary (clock, true, 0.0);
        }
        else
        {
            const double stepQuarters = seq::patternOfId (*project, livePattern).stepPpq();
            const double length = static_cast<double> (model::kTrigQuantSteps[quant - 2]) * stepQuarters;
            const double first = clock.patternStartQuarters;
            const double boundary = first + std::ceil ((clock.ppq (clock.sample) - first) / length - 1.0e-6) * length;
            at = std::max<std::int64_t> (clock.anchorSample + std::llround ((boundary - clock.anchorPpq) * clock.samplesPerQuarter),
                                         clock.sample);
        }

        if (at <= clock.sample)
            return false;

        auto& slotted = deferred[static_cast<std::size_t> (track)];
        slotted = start;
        slotted.active = true;
        slotted.released = false;
        slotted.at = at;
        return true;
    }

    int SamplerProcessor::nextDeferred (int offset, bool including) const noexcept
    {
        int best = -1;
        std::int64_t bestAt = 0;

        for (int t = 0; t < kNumTracks; ++t)
        {
            const auto& d = deferred[static_cast<std::size_t> (t)];
            const auto due = d.at - blockClock;

            if (d.active && (due < offset || (due == offset && including)) && (best < 0 || d.at < bestAt))
            {
                best = t;
                bestAt = d.at;
            }
        }

        return best;
    }

    void SamplerProcessor::startDeferred (int track, int offset) noexcept
    {
        auto& d = deferred[static_cast<std::size_t> (track)];
        const auto start = d;
        d.active = false;
        d.released = false;
        startingDeferred = true;

        if (start.kind == DeferredStart::Kind::Pad)
        {
            const bool sounded = startPlayed (start.request, samplesPerQuarter, offset, start.velocity);
            const auto key = std::uint32_t { 1 } << track;

            if (sounded && start.released) // relâchée avant le départ : la note reprend sa durée de Gate
            {
                voices[static_cast<std::size_t> (track)].setGate (heldGate[static_cast<std::size_t> (track)]);
                heldKeys &= ~key;
                retrigs[static_cast<std::size_t> (track)].active = false;
            }
            else if (sounded)
            {
                keyHeld[static_cast<std::size_t> (track)] = start.key;
            }
        }
        else
        {
            startMidiNote (track, start.note, start.velocity, offset);

            if (start.released)
            {
                voices[static_cast<std::size_t> (track)].release();
                midiHeld[static_cast<std::size_t> (track)] = -1;
            }
        }

        startingDeferred = false;
    }

    void SamplerProcessor::cancelDeferred() noexcept
    {
        for (auto& d : deferred)
            d = {};

        for (auto& r : retrigs)
            r = {};
    }
}
