#include <decatrack/core/sample/StaticStream.h>

#include <algorithm>

// Côté thread de streaming du flux Static : commandes, lecture du disque (à l'endroit ou à rebours).
namespace decatrack::sample
{
    void StaticStream::takeCommands()
    {
        Command command;
        bool received = false;

        // Seule la dernière commande compte : l'audio ne joue que le dernier sample demandé.
        Command latest;

        while (commands.tryPop (command))
        {
            latest = command;
            received = true;
        }

        if (! received)
            return;

        owned = latest.sample != nullptr ? latest.sample->weak_from_this().lock() : nullptr;
        workerGeneration = latest.generation;
        workerRegion = latest.region;
        workerNextFrame = latest.startFrame;

        for (auto& chunk : chunks)
            chunk = {};
    }

    float* StaticStream::chunkChannel (int chunk, int channel) noexcept
    {
        const auto index = static_cast<std::size_t> (chunk) * kMaxSampleChannels + static_cast<std::size_t> (channel);
        return chunkStorage.data() + index * static_cast<std::size_t> (blockFrames);
    }

    // Morceau en mémoire qui contient la trame frame du fichier, lu au besoin (le moins récent est remplacé).
    int StaticStream::chunkFor (std::int64_t frame, std::vector<std::uint8_t>& scratch)
    {
        const auto first = frame - frame % blockFrames;

        for (int k = 0; k < 2; ++k)
            if (chunks[k].first == first)
                return lastChunk = k;

        const int k = 1 - lastChunk;
        const auto n = std::min<std::int64_t> (blockFrames, owned->numFrames() - first);
        float* dest[kMaxSampleChannels] {};

        for (int c = 0; c < owned->numChannels(); ++c)
            dest[c] = chunkChannel (k, c);

        if (! owned->readFrames (first, n, dest, scratch))
        {
            // Erreur disque : le morceau est rendu en silence plutôt que de bloquer le flux.
            readErrorCount.fetch_add (1, std::memory_order_relaxed);

            for (int c = 0; c < owned->numChannels(); ++c)
                std::fill (dest[c], dest[c] + n, 0.0f);
        }

        chunks[k] = { first, n };
        return lastChunk = k;
    }

    // count trames de run, dans l'ordre où elles se jouent.
    void StaticStream::readRun (const FrameRun& run, std::int64_t count, float* const* dest,
                                std::vector<std::uint8_t>& scratch)
    {
        for (std::int64_t i = 0; i < count;)
        {
            const auto frame = run.backwards ? run.first - i : run.first + i;
            const int k = chunkFor (frame, scratch);
            const auto at = frame - chunks[k].first;
            const auto n = std::min (count - i, run.backwards ? at + 1 : chunks[k].count - at);

            for (int c = 0; c < owned->numChannels(); ++c)
            {
                const float* from = chunkChannel (k, c) + at;

                if (run.backwards)
                    std::reverse_copy (from - n + 1, from + 1, dest[c] + i);
                else
                    std::copy (from, from + n, dest[c] + i);
            }

            i += n;
        }
    }

    int StaticStream::fill (std::vector<std::uint8_t>& scratch)
    {
        if (owned == nullptr)
            return 0;

        const int numChannels = owned->numChannels();
        const auto end = workerRegion.end();
        int count = 0;
        std::uint32_t block = 0;

        while (workerNextFrame < end && freeBlocks.tryPop (block))
        {
            const auto n = std::min<std::int64_t> (blockFrames, end - workerNextFrame);

            for (std::int64_t filled = 0; filled < n;)
            {
                const auto run = workerRegion.run (workerNextFrame + filled);
                const auto part = std::min (n - filled, run.count);
                float* dest[kMaxSampleChannels] {};

                for (int c = 0; c < numChannels; ++c)
                    dest[c] = blockChannel (block, c) + filled;

                readRun (run, part, dest, scratch);
                filled += part;
            }

            filledBlocks.tryPush (FilledBlock { block, workerGeneration, workerNextFrame, static_cast<std::int32_t> (n) });
            workerNextFrame += n;
            ++count;
        }

        return count;
    }
}
