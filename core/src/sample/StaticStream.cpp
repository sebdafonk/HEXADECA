#include <decatrack/core/sample/StaticStream.h>

#include <algorithm>
#include <limits>

// Côté audio du flux Static ; la lecture du disque : StaticStreamDisk.cpp.

namespace decatrack::sample
{
    StaticStream::StaticStream (const StaticStreamConfig& config)
        : blockFrames (std::max (config.blockFrames, 16)),
          numBlocks (std::max (config.numBlocks, 2)),
          storage (static_cast<std::size_t> (numBlocks) * kMaxSampleChannels * static_cast<std::size_t> (blockFrames), 0.0f),
          commands (static_cast<std::size_t> (std::max (config.commandCapacity, 2))),
          freeBlocks (static_cast<std::size_t> (numBlocks)),
          filledBlocks (static_cast<std::size_t> (numBlocks)),
          chunkStorage (2 * kMaxSampleChannels * static_cast<std::size_t> (blockFrames), 0.0f)
    {
        // Avant le démarrage des threads : tous les blocs sont libres.
        for (int b = 0; b < numBlocks; ++b)
            freeBlocks.tryPush (static_cast<std::uint32_t> (b));
    }

    float* StaticStream::blockChannel (std::uint32_t block, int channel) noexcept
    {
        const auto index = static_cast<std::size_t> (block) * kMaxSampleChannels + static_cast<std::size_t> (channel);
        return storage.data() + index * static_cast<std::size_t> (blockFrames);
    }

    // ---------------------------------------------------------------- thread audio

    void StaticStream::sendCommand (const StaticSample* sample, std::int64_t diskStart) noexcept
    {
        ++generation;
        recycleBlocks();

        if (! commands.tryPush (Command { sample, generation, region, diskStart }))
        {
            droppedCommandCount.fetch_add (1, std::memory_order_relaxed);
            sample = nullptr; // le thread de streaming n'en tient pas de référence : ne pas le jouer
        }

        playing = sample;
        active = sample != nullptr;
        inUnderrun = false;
    }

    bool StaticStream::start (const StaticSample* sample, const PlayRegion& newRegion) noexcept
    {
        return startAt (sample, newRegion, 0);
    }

    bool StaticStream::start (const StaticSample* sample, std::int64_t startFrame) noexcept
    {
        if (sample == nullptr)
            return startAt (nullptr, {}, 0);

        const auto length = sample->numFrames();
        return startAt (sample, { 0, length }, std::clamp<std::int64_t> (startFrame, 0, length));
    }

    bool StaticStream::startAt (const StaticSample* sample, const PlayRegion& newRegion, std::int64_t index) noexcept
    {
        if (sample == nullptr)
        {
            stop();
            return true;
        }

        region = newRegion;
        nextFrame = index;

        // Le preload couvre le début (ou la fin) du fichier : le disque n'est lu qu'après. Un premier
        // passage entier en mémoire : toute la note l'est, boucles comprises.
        auto resident = index;
        const float* unused[kMaxSampleChannels] {};

        while (resident < region.length)
        {
            const auto run = region.run (resident);
            const auto n = sample->residentFrames (run.first, run.backwards, unused);

            if (n <= 0)
                break;

            resident += std::min (n, run.count);
        }

        memoryUntil = resident >= region.length ? std::numeric_limits<std::int64_t>::max() : resident;
        sendCommand (sample, memoryUntil);

        if (playing == nullptr)
            return false;

        active = nextFrame < region.end();
        return true;
    }

    void StaticStream::stop() noexcept
    {
        if (playing != nullptr || active)
            sendCommand (nullptr, 0);
    }

    void StaticStream::recycleBlocks() noexcept
    {
        // Les deux files ont la capacité de tous les blocs : ces push ne peuvent pas échouer.
        if (hasCurrent)
            freeBlocks.tryPush (current.block);

        hasCurrent = false;
        FilledBlock block;

        while (filledBlocks.tryPop (block))
            freeBlocks.tryPush (block.block);
    }

    bool StaticStream::acquireBlockFor (std::int64_t frame) noexcept
    {
        for (;;)
        {
            if (! hasCurrent)
            {
                if (! filledBlocks.tryPop (current))
                    return false;

                hasCurrent = true;
            }

            const bool stale = current.generation != generation || current.startFrame + current.numFrames <= frame;

            if (! stale)
                return current.startFrame <= frame; // bloc en avance : on le garde pour plus tard

            freeBlocks.tryPush (current.block);
            hasCurrent = false;
        }
    }

    void StaticStream::copyOut (float* const* dest, int numDestChannels, int destOffset,
                                const float* const* source, int numSourceChannels, int numFrames, bool backwards) noexcept
    {
        for (int c = 0; c < numDestChannels; ++c)
        {
            const float* from = source[std::min (c, numSourceChannels - 1)];

            if (backwards)
                for (int i = 0; i < numFrames; ++i)
                    dest[c][destOffset + i] = from[-i];
            else
                std::copy (from, from + numFrames, dest[c] + destOffset);
        }
    }

    void StaticStream::read (float* const* dest, int numDestChannels, int numFrames) noexcept
    {
        int done = 0;

        while (done < numFrames)
        {
            const int remaining = numFrames - done;

            if (! active || playing == nullptr)
            {
                for (int c = 0; c < numDestChannels; ++c)
                    std::fill (dest[c] + done, dest[c] + numFrames, 0.0f);

                return;
            }

            const auto end = region.end();

            if (nextFrame >= end)
            {
                stop(); // fin de la zone : le thread de streaming peut lâcher sa référence
                continue;
            }

            const int numChannels = playing->numChannels();
            const float* source[kMaxSampleChannels] {};

            if (nextFrame < memoryUntil)
            {
                const auto run = region.run (nextFrame);
                const auto resident = playing->residentFrames (run.first, run.backwards, source);
                const int n = static_cast<int> (std::min ({ static_cast<std::int64_t> (remaining), run.count, resident,
                                                            memoryUntil - nextFrame }));

                copyOut (dest, numDestChannels, done, source, numChannels, n, run.backwards);
                done += n;
                nextFrame += n;
                inUnderrun = false;
                continue;
            }

            if (! acquireBlockFor (nextFrame))
            {
                // Sous-remplissage : silence jusqu'au prochain bloc connu (ou jusqu'à la fin de l'appel).
                const auto until = hasCurrent ? current.startFrame : end;
                const int n = static_cast<int> (std::min<std::int64_t> (remaining, until - nextFrame));

                for (int c = 0; c < numDestChannels; ++c)
                    std::fill (dest[c] + done, dest[c] + done + n, 0.0f);

                underrunFrameCount.fetch_add (static_cast<std::uint64_t> (n), std::memory_order_relaxed);

                if (! inUnderrun)
                    underrunEventCount.fetch_add (1, std::memory_order_relaxed);

                inUnderrun = true;
                done += n;
                nextFrame += n;
                continue;
            }

            const auto offset = nextFrame - current.startFrame;
            const int n = static_cast<int> (std::min<std::int64_t> (remaining, current.numFrames - offset));

            for (int c = 0; c < numChannels; ++c)
                source[c] = blockChannel (current.block, c) + offset;

            copyOut (dest, numDestChannels, done, source, numChannels, n, false); // bloc : déjà dans l'ordre
            done += n;
            nextFrame += n;
            inUnderrun = false;

            if (offset + n == current.numFrames)
            {
                freeBlocks.tryPush (current.block);
                hasCurrent = false;
            }
        }
    }
}
