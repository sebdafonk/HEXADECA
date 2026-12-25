#include <decatrack/core/live/LooperMemory.h>

namespace decatrack::live
{
    std::uint32_t pickupTracks (const model::Project& project) noexcept
    {
        std::uint32_t mask = 0;

        for (int b = 0; b < model::kNumBanks; ++b)
            for (int p = 0; p < model::kPartsPerBank; ++p)
                for (int t = 0; t < kNumTracks; ++t)
                    if (project.part (b, p).track (t).machine == model::MachineType::Pickup)
                        mask |= std::uint32_t { 1 } << t;

        return mask;
    }

    void LooperMemory::setCapacity (std::int64_t newFrames)
    {
        const std::scoped_lock lock (mutex);

        if (newFrames != frames.load())
        {
            for (std::size_t t = 0; t < storage.size(); ++t)
            {
                published[t].store (nullptr, std::memory_order_release);
                storage[t].reset();
            }

            frames.store (newFrames);
        }

        allocate();
    }

    void LooperMemory::reserve (std::uint32_t trackMask)
    {
        const std::scoped_lock lock (mutex);
        wanted |= trackMask;
        allocate();
    }

    void LooperMemory::allocate()
    {
        const auto size = static_cast<std::size_t> (frames.load());

        if (size == 0)
            return;

        for (int t = 0; t < kNumTracks; ++t)
        {
            const auto i = static_cast<std::size_t> (t);

            if ((wanted & (std::uint32_t { 1 } << t)) == 0 || storage[i] != nullptr)
                continue;

            storage[i] = std::make_unique<float[]> (2 * size);
            published[i].store (storage[i].get(), std::memory_order_release);
        }
    }
}
