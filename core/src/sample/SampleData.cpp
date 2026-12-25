#include <decatrack/core/sample/SampleData.h>

#include <algorithm>

namespace decatrack::sample
{
    std::unique_ptr<SampleData> loadSampleData (const std::filesystem::path& file, std::string& error)
    {
        FileByteSource source;

        if (! source.open (file))
        {
            error = "file missing or unreadable";
            return nullptr;
        }

        auto data = std::make_unique<SampleData>();
        data->file = file;
        data->info = decodeAudioFile (source, data->audio);

        if (! data->info.valid)
        {
            error = data->info.error;
            return nullptr;
        }

        return data;
    }

    std::shared_ptr<StaticSample> StaticSample::open (const std::filesystem::path& file, std::int64_t preloadFrames,
                                                      std::string& error)
    {
        std::shared_ptr<StaticSample> sample (new StaticSample());
        sample->path = file;

        if (! sample->source.open (file))
        {
            error = "file missing or unreadable";
            return nullptr;
        }

        sample->header = parseAudioFile (sample->source);

        if (! sample->header.valid)
        {
            error = sample->header.error;
            return nullptr;
        }

        const int numChannels = sample->header.numChannelsKept();
        const auto numPreload = std::clamp<std::int64_t> (preloadFrames, 0, sample->header.numFrames);
        const auto numTail = std::min (numPreload, sample->header.numFrames - numPreload);
        std::vector<std::uint8_t> scratch;

        const auto decode = [&] (render::MultiChannelBuffer& buffer, std::int64_t start, std::int64_t count)
        {
            buffer.setSize (numChannels, count);
            std::vector<float*> dest (static_cast<std::size_t> (numChannels));

            for (int c = 0; c < numChannels; ++c)
                dest[static_cast<std::size_t> (c)] = buffer.channel (c);

            return sample->readFrames (start, count, dest.data(), scratch);
        };

        if (! decode (sample->preloaded, 0, numPreload)
            || ! decode (sample->tail, sample->header.numFrames - numTail, numTail))
        {
            error = "file read error";
            return nullptr;
        }

        return sample;
    }

    std::int64_t StaticSample::residentFrames (std::int64_t frame, bool backwards,
                                               const float* (&channels)[kMaxSampleChannels]) const noexcept
    {
        const auto head = preloadFrames();
        const auto fromTail = tailStart();
        const render::MultiChannelBuffer* buffer = nullptr;
        std::int64_t offset = 0, size = 0;

        if (frame >= 0 && frame < head)
        {
            buffer = &preloaded;
            offset = frame;
            size = head;
        }
        else if (frame >= fromTail && frame < header.numFrames)
        {
            buffer = &tail;
            offset = frame - fromTail;
            size = tail.numFrames();
        }
        else
        {
            return 0;
        }

        for (int c = 0; c < buffer->numChannels(); ++c)
            channels[c] = buffer->channel (c) + offset;

        return backwards ? offset + 1 : size - offset;
    }

    bool StaticSample::readFrames (std::int64_t startFrame, std::int64_t count, float* const* dest,
                                   std::vector<std::uint8_t>& scratch) const
    {
        return sample::readFrames (source, header, startFrame, count, dest, numChannels(), scratch);
    }
}
