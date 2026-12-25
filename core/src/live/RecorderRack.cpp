#include <decatrack/core/live/RecorderRack.h>

#include <algorithm>

namespace decatrack::live
{
    std::uint32_t recorderTracks (const model::Project& project) noexcept
    {
        std::uint32_t mask = 0;
        const auto bit = [] (int track) { return std::uint32_t { 1 } << track; };
        const auto useSlot = [&mask, &bit] (int slot)
        {
            if (isRecorderSlot (slot))
                mask |= bit (recorderOfSlot (slot));
        };

        for (int b = 0; b < model::kNumBanks; ++b)
        {
            for (int p = 0; p < model::kPartsPerBank; ++p)
            {
                const auto& saved = project.banks[static_cast<std::size_t> (b)].savedParts[static_cast<std::size_t> (p)];

                for (int t = 0; t < kNumTracks; ++t)
                {
                    useSlot (project.part (b, p).track (t).sampleSlot);

                    if (saved)
                        useSlot ((*saved)->track (t).sampleSlot);
                }
            }

            for (int p = 0; p < model::kPatternsPerBank; ++p)
                for (int t = 0; t < kNumTracks; ++t)
                    for (const auto& step : project.pattern (b, p).tracks[static_cast<std::size_t> (t)].steps)
                    {
                        if (step.record)
                            mask |= bit (t);

                        if (step.locks.empty())
                            continue;

                        if (const auto* lock = step.findLock (model::ParamId::SampleLock))
                            useSlot (static_cast<int> (lock->value + 0.5f) - 1);
                    }
        }

        return mask;
    }

    void RecorderRack::prepare (double sampleRate, double maxSeconds)
    {
        const double rate = sampleRate > 0.0 ? sampleRate : 48000.0;
        memory.setCapacity (std::max<std::int64_t> (1, static_cast<std::int64_t> (maxSeconds * rate)));

        for (int t = 0; t < kNumTracks; ++t)
        {
            recorder (t).setBuffer (memory.data (t), memory.capacity());
            recorder (t).prepare (rate);
        }

        publishViews();
        endBlock();
    }

    bool RecorderRack::pushCommand (int track, RecorderCommand command) noexcept
    {
        if (track < 0 || track >= kNumTracks)
            return false;

        return commands.tryPush ({ static_cast<std::uint8_t> (track), command });
    }

    RecorderStatus RecorderRack::status (int track) const noexcept
    {
        const auto& p = published[static_cast<std::size_t> (track)];
        RecorderStatus s;
        s.recording = p.recording.load (std::memory_order_relaxed);
        s.armed = p.armed.load (std::memory_order_relaxed);
        s.filled = p.filled.load (std::memory_order_relaxed);
        s.frames = p.frames.load (std::memory_order_relaxed);
        s.target = p.target.load (std::memory_order_relaxed);
        return s;
    }

    void RecorderRack::publishViews() noexcept
    {
        for (int t = 0; t < kNumTracks; ++t)
            buffers[static_cast<std::size_t> (t)] = recorder (t).view();
    }

    void RecorderRack::beginBlock (const LoopClock& clock, bool transportMoved, bool transportStopped) noexcept
    {
        for (int t = 0; t < kNumTracks; ++t)
        {
            recorder (t).setBuffer (memory.data (t), memory.capacity());

            if (transportMoved)
                recorder (t).transportMoved (clock);

            if (transportStopped)
                recorder (t).transportStopped();
        }

        publishViews();
    }

    std::uint32_t RecorderRack::internalSources() const noexcept
    {
        std::uint32_t mask = 0;

        for (const auto& r : recorders)
            if (const int source = r.internalSource(); source > 0)
                mask |= std::uint32_t { 1 } << (source - 1);

        return mask;
    }

    void RecorderRack::process (std::int64_t firstSample, const float* inA, const float* inB, int numSamples,
                                const float* const* internal, const float* inC, const float* inD) noexcept
    {
        for (int t = 0; t < kNumTracks; ++t)
        {
            auto& r = recorder (t);

            const int source = r.internalSource();

            // Le raccord d'une source interne suit le même passage que son enregistrement.
            if (r.isIdle() || (source > 0) != (internal != nullptr))
                continue;

            r.process (firstSample, inA, inB, numSamples,
                       source > 0 ? internal[2 * (source - 1)] : nullptr, source > 0 ? internal[2 * (source - 1) + 1] : nullptr,
                       inC, inD);
            buffers[static_cast<std::size_t> (t)] = r.view();
        }
    }

    std::uint32_t RecorderRack::writingTracks() const noexcept
    {
        std::uint32_t mask = 0;

        for (int t = 0; t < kNumTracks; ++t)
            if (! recorders[static_cast<std::size_t> (t)].isIdle())
                mask |= std::uint32_t { 1 } << t;

        return mask;
    }

    void RecorderRack::endBlock() noexcept
    {
        for (int t = 0; t < kNumTracks; ++t)
        {
            const auto s = recorder (t).status();
            auto& p = published[static_cast<std::size_t> (t)];
            p.recording.store (s.recording, std::memory_order_relaxed);
            p.armed.store (s.armed, std::memory_order_relaxed);
            p.filled.store (s.filled, std::memory_order_relaxed);
            p.frames.store (s.frames, std::memory_order_relaxed);
            p.target.store (s.target, std::memory_order_relaxed);
        }
    }
}
