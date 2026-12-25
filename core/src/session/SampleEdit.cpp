#include <decatrack/core/session/SampleEdit.h>
#include <decatrack/core/session/SliceEditing.h>

#include <algorithm>
#include <cmath>

namespace decatrack::session
{
    FrameRange rangeOf (const render::MultiChannelBuffer& audio, float start, float end) noexcept
    {
        const auto frames = audio.numFrames();

        if (frames <= 0)
            return {};

        FrameRange range { model::frameOfFraction (frames, start), model::frameOfFraction (frames, end) };

        if (range.last <= range.first)
            range.last = std::min (frames, range.first + 1);

        if (range.last <= range.first)
            range.first = range.last - 1;

        return range;
    }

    void reverseRange (render::MultiChannelBuffer& audio, FrameRange range) noexcept
    {
        for (int c = 0; c < audio.numChannels(); ++c)
            std::reverse (audio.channel (c) + range.first, audio.channel (c) + range.last);
    }

    void fadeInRange (render::MultiChannelBuffer& audio, FrameRange range) noexcept
    {
        const auto n = range.length();

        for (int c = 0; c < audio.numChannels(); ++c)
            for (std::int64_t i = 0; i < n; ++i)
                audio.channel (c)[range.first + i] *= static_cast<float> (i) / static_cast<float> (n);
    }

    void fadeOutRange (render::MultiChannelBuffer& audio, FrameRange range) noexcept
    {
        const auto n = range.length();

        for (int c = 0; c < audio.numChannels(); ++c)
            for (std::int64_t i = 0; i < n; ++i)
                audio.channel (c)[range.first + i] *= static_cast<float> (n - 1 - i) / static_cast<float> (n);
    }

    void gainRange (render::MultiChannelBuffer& audio, FrameRange range, float gain) noexcept
    {
        for (int c = 0; c < audio.numChannels(); ++c)
            for (auto i = range.first; i < range.last; ++i)
                audio.channel (c)[i] *= gain;
    }

    bool normaliseRange (render::MultiChannelBuffer& audio, FrameRange range) noexcept
    {
        float peak = 0.0f;

        for (int c = 0; c < audio.numChannels(); ++c)
            for (auto i = range.first; i < range.last; ++i)
                peak = std::max (peak, std::abs (audio.channel (c)[i]));

        if (! (peak > 0.0f))
            return false;

        gainRange (audio, range, 1.0f / peak);
        return true;
    }

    render::MultiChannelBuffer extractRange (const render::MultiChannelBuffer& audio, FrameRange range)
    {
        render::MultiChannelBuffer out (audio.numChannels(), range.length());

        for (int c = 0; c < audio.numChannels(); ++c)
            std::copy (audio.channel (c) + range.first, audio.channel (c) + range.last, out.channel (c));

        return out;
    }

    bool deleteAtEdge (const render::MultiChannelBuffer& audio, FrameRange range, render::MultiChannelBuffer& out, FrameRange& kept)
    {
        const auto frames = audio.numFrames();

        if (range.length() <= 0 || range.length() >= frames)
            return false;

        if (range.first == 0)
            kept = { range.last, frames };
        else if (range.last == frames)
            kept = { 0, range.first };
        else
            return false;

        out = extractRange (audio, kept);
        return true;
    }

    model::SampleSetup cropSetup (const model::SampleSetup& setup, float from, float to)
    {
        const float span = to - from;
        auto result = setup;
        result.trimStart = 0.0f;
        result.trimEnd = 1.0f;
        result.loopPoint = -1.0f;

        if (! (span > 0.0f) || ! result.hasSlices())
            return model::normaliseSetup (result);

        const auto free = withFreeSlices (setup);
        const auto remap = [&] (float f) { return std::clamp ((f - from) / span, 0.0f, 1.0f); };
        result.points.clear();

        for (auto slice : free.points)
        {
            if (slice.end <= from || slice.start >= to)
                continue;

            slice.loop = slice.loop > from && slice.loop < to ? remap (slice.loop) : -1.0f;
            slice.start = remap (slice.start);
            slice.end = remap (slice.end);
            result.points.push_back (slice);
        }

        result.slices = static_cast<int> (result.points.size());
        return model::normaliseSetup (result);
    }
}
