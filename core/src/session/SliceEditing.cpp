#include <decatrack/core/session/SliceEditing.h>

#include <decatrack/core/session/LockEditing.h>

#include <cmath>

namespace decatrack::session
{
    namespace
    {
        bool validIndex (const model::SampleSetup& setup, int index) noexcept
        {
            return index >= 0 && index < static_cast<int> (setup.points.size());
        }

        // Applique une modification à la slice index d'une grille ou d'une liste libre.
        template <typename Fn>
        bool editSlice (model::SampleSetup& setup, int index, Fn&& fn)
        {
            auto edited = withFreeSlices (setup);

            if (! validIndex (edited, index))
                return false;

            fn (edited.points[static_cast<std::size_t> (index)]);
            edited = model::normaliseSetup (edited);

            if (edited == setup)
                return false;

            setup = std::move (edited);
            return true;
        }

        float sumAt (const render::MultiChannelBuffer& audio, std::int64_t frame) noexcept
        {
            float sum = 0.0f;

            for (int c = 0; c < audio.numChannels(); ++c)
                sum += audio.channel (c)[frame];

            return sum;
        }

        template <typename Choose>
        int lockSlices (model::Project& project, PatternRef ref, int track, int numSlices, Choose&& choose)
        {
            if (! model::isValidTrack (track) || numSlices < 1 || ref.bank < 0 || ref.bank >= model::kNumBanks
                || ref.pattern < 0 || ref.pattern >= model::kPatternsPerBank)
                return 0;

            const int length = project.pattern (ref.bank, ref.pattern).trackLength (track);
            int count = 0;

            for (int step = 0; step < length; ++step)
            {
                if (project.pattern (ref.bank, ref.pattern).step (track, step).trig != model::TrigType::Sample)
                    continue;

                setStepLock (project, ref, track, step, model::ParamId::Slice, static_cast<float> (choose (count) + 1));
                ++count;
            }

            return count;
        }
    }

    model::SampleSetup withFreeSlices (const model::SampleSetup& setup)
    {
        auto result = setup;

        if (! result.points.empty() || result.slices < 2)
            return result;

        for (int i = 0; i < setup.slices; ++i)
        {
            model::Slice slice;
            slice.start = static_cast<float> (i) / static_cast<float> (setup.slices);
            slice.end = static_cast<float> (i + 1) / static_cast<float> (setup.slices);
            result.points.push_back (slice);
        }

        return result;
    }

    int sliceAt (const model::SampleSetup& setup, float position) noexcept
    {
        if (! setup.points.empty())
        {
            for (int i = static_cast<int> (setup.points.size()); --i >= 0;)
            {
                const auto& s = setup.points[static_cast<std::size_t> (i)];

                if (position >= s.start && position < s.end)
                    return i;
            }

            return -1;
        }

        if (setup.slices < 2 || position < 0.0f || position >= 1.0f)
            return -1;

        return static_cast<int> (position * static_cast<float> (setup.slices));
    }

    bool addSlice (model::SampleSetup& setup, float position)
    {
        auto edited = withFreeSlices (setup);

        if (! (position >= 0.0f && position < 1.0f) || sliceAt (edited, position) >= 0
            || static_cast<int> (edited.points.size()) >= model::kMaxSlices)
            return false;

        model::Slice slice;
        slice.start = position;
        slice.end = 1.0f;

        for (const auto& other : edited.points)
            if (other.start > position)
                slice.end = std::min (slice.end, other.start);

        edited.points.push_back (slice);
        setup = model::normaliseSetup (edited);
        return true;
    }

    bool deleteSlice (model::SampleSetup& setup, int index)
    {
        auto edited = withFreeSlices (setup);

        if (! validIndex (edited, index))
            return false;

        edited.points.erase (edited.points.begin() + index);
        edited.slices = 0; // liste vide : plus de grille non plus
        setup = model::normaliseSetup (edited);
        return true;
    }

    void deleteAllSlices (model::SampleSetup& setup)
    {
        setup.points.clear();
        setup.slices = 0;
    }

    int setSliceBounds (model::SampleSetup& setup, int index, float start, float end)
    {
        auto edited = withFreeSlices (setup);

        if (! validIndex (edited, index))
            return -1;

        auto slice = edited.points[static_cast<std::size_t> (index)];
        slice.start = start;
        slice.end = end;
        slice = model::normaliseSlice (slice);
        edited.points[static_cast<std::size_t> (index)] = slice;
        setup = model::normaliseSetup (edited);

        for (int i = 0; i < static_cast<int> (setup.points.size()); ++i)
            if (setup.points[static_cast<std::size_t> (i)] == slice)
                return i;

        return -1;
    }

    bool setSliceLoop (model::SampleSetup& setup, int index, float position)
    {
        return editSlice (setup, index, [position] (model::Slice& s) { s.loop = position; });
    }

    bool toggleSliceReverse (model::SampleSetup& setup, int index)
    {
        return editSlice (setup, index, [] (model::Slice& s) { s.reverse = ! s.reverse; });
    }

    bool setSliceGain (model::SampleSetup& setup, int index, float gain)
    {
        return editSlice (setup, index, [gain] (model::Slice& s) { s.gain = gain; });
    }

    void createSliceGrid (model::SampleSetup& setup, int count)
    {
        const auto attributes = setup;
        setup = model::makeSampleSetup (count, setup.bpm);
        model::copyAttributes (attributes, setup);

        if (! attributes.hasTrim() || setup.slices < 2)
            return;

        // Grille entre le début et la fin du trim : des slices libres qui se touchent.
        const float span = attributes.trimEnd - attributes.trimStart;

        for (int i = 0; i < setup.slices; ++i)
        {
            model::Slice slice;
            slice.start = attributes.trimStart + span * static_cast<float> (i) / static_cast<float> (setup.slices);
            slice.end = attributes.trimStart + span * static_cast<float> (i + 1) / static_cast<float> (setup.slices);
            setup.points.push_back (slice);
        }
    }

    float normaliseGain (const render::MultiChannelBuffer& audio, float start, float end) noexcept
    {
        const auto first = model::frameOfFraction (audio.numFrames(), start);
        const auto last = model::frameOfFraction (audio.numFrames(), end);
        float peak = 0.0f;

        for (int c = 0; c < audio.numChannels(); ++c)
            for (auto i = first; i < last; ++i)
                peak = std::max (peak, std::abs (audio.channel (c)[i]));

        return peak > 0.0f ? std::min (1.0f / peak, model::kMaxSliceGain) : 1.0f;
    }

    std::int64_t nearestZeroCrossing (const render::MultiChannelBuffer& audio, std::int64_t frame, std::int64_t window) noexcept
    {
        const auto frames = audio.numFrames();

        if (frame <= 0 || frame >= frames)
            return frame; // début et fin du sample : inchangés

        for (std::int64_t distance = 0; distance <= window; ++distance)
            for (const auto at : { frame - distance, frame + distance })
                if (at > 0 && at < frames)
                {
                    const float before = sumAt (audio, at - 1), here = sumAt (audio, at);

                    if (here == 0.0f || (before < 0.0f && here > 0.0f) || (before > 0.0f && here < 0.0f))
                        return at;
                }

        return frame;
    }

    void alignSlicesToZeroCrossings (model::SampleSetup& setup, const render::MultiChannelBuffer& audio, std::int64_t window)
    {
        auto edited = withFreeSlices (setup);
        const auto frames = audio.numFrames();

        if (frames <= 0 || edited.points.empty())
            return;

        const auto align = [&] (float position)
        {
            const auto frame = nearestZeroCrossing (audio, model::frameOfFraction (frames, position), window);
            return static_cast<float> (static_cast<double> (frame) / static_cast<double> (frames));
        };

        for (auto& slice : edited.points)
        {
            slice.start = align (slice.start);
            slice.end = align (slice.end);
        }

        setup = model::normaliseSetup (edited);
    }

    int lockSlicesInOrder (model::Project& project, PatternRef ref, int track, int numSlices)
    {
        return lockSlices (project, ref, track, numSlices, [numSlices] (int i) { return i % numSlices; });
    }

    int lockSlicesRandomly (model::Project& project, PatternRef ref, int track, int numSlices, std::uint32_t seed)
    {
        std::uint32_t state = seed != 0 ? seed : 1u;

        return lockSlices (project, ref, track, numSlices, [&state, numSlices] (int)
        {
            state ^= state << 13; // xorshift32
            state ^= state >> 17;
            state ^= state << 5;
            return static_cast<int> (state % static_cast<std::uint32_t> (numSlices));
        });
    }
}
