#include <decatrack/core/session/TransientSlices.h>
#include <decatrack/core/session/SliceEditing.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace decatrack::session
{
    namespace
    {
        constexpr double kSilenceDb = -120.0;

        struct Onset
        {
            std::int64_t frame = 0;
            double rise = 0.0; // montée en dB, pour garder les plus fortes
        };

        // Niveau de chaque fenêtre de hop trames, en dB (énergie moyenne de tous les canaux).
        std::vector<double> hopLevels (const render::MultiChannelBuffer& audio, std::int64_t hop)
        {
            const auto frames = audio.numFrames();
            const int channels = audio.numChannels();
            std::vector<double> levels;
            levels.reserve (static_cast<std::size_t> (frames / hop + 1));

            for (std::int64_t begin = 0; begin < frames; begin += hop)
            {
                const auto end = std::min (frames, begin + hop);
                double energy = 0.0;

                for (int c = 0; c < channels; ++c)
                    for (auto f = begin; f < end; ++f)
                        energy += static_cast<double> (audio.channel (c)[f]) * audio.channel (c)[f];

                energy /= static_cast<double> ((end - begin) * std::max (channels, 1));
                levels.push_back (energy > 1.0e-12 ? 10.0 * std::log10 (energy) : kSilenceDb);
            }

            return levels;
        }

        float absAt (const render::MultiChannelBuffer& audio, std::int64_t frame) noexcept
        {
            float peak = 0.0f;

            for (int c = 0; c < audio.numChannels(); ++c)
                peak = std::max (peak, std::abs (audio.channel (c)[frame]));

            return peak;
        }

        // Début précis d'une attaque dans [begin, end) : première trame au quart de la crête locale,
        // reculée au passage par zéro le plus proche.
        std::int64_t attackFrame (const render::MultiChannelBuffer& audio, std::int64_t begin, std::int64_t end, double sampleRate)
        {
            float peak = 0.0f;

            for (auto f = begin; f < end; ++f)
                peak = std::max (peak, absAt (audio, f));

            auto frame = begin;

            while (frame < end && absAt (audio, frame) < 0.25f * peak)
                ++frame;

            if (frame >= end)
                frame = begin;

            return nearestZeroCrossing (audio, frame, static_cast<std::int64_t> (sampleRate * 0.001));
        }
    }

    std::vector<std::int64_t> detectTransients (const render::MultiChannelBuffer& audio, double sampleRate, float thresholdDb)
    {
        const auto frames = audio.numFrames();

        if (! (thresholdDb > 0.0f) || frames <= 0 || ! (sampleRate > 0.0) || audio.numChannels() < 1)
            return {};

        const auto hop = std::max<std::int64_t> (16, std::llround (sampleRate * kTransientHopSeconds));
        const auto gapHops = std::max<std::int64_t> (1, std::llround (kTransientMinGapSeconds / kTransientHopSeconds));
        const auto levels = hopLevels (audio, hop);
        const double peak = *std::max_element (levels.begin(), levels.end());

        if (peak <= kSilenceDb)
            return {};

        const double floor = peak - kTransientFloorDb;
        const auto levelAt = [&] (std::int64_t h) { return h >= 0 ? levels[static_cast<std::size_t> (h)] : kSilenceDb; };

        std::vector<Onset> onsets;
        std::int64_t lastHop = -gapHops - 1;

        for (std::int64_t h = 0; h < static_cast<std::int64_t> (levels.size()); ++h)
        {
            const double level = levelAt (h);
            const double rise = level - std::max (std::min (levelAt (h - 1), levelAt (h - 2)), floor - thresholdDb);

            if (level < floor || rise < thresholdDb || h - lastHop < gapHops)
                continue;

            // La montée peut s'étaler sur la fenêtre précédente : l'attaque est cherchée dans les deux.
            const auto begin = std::max<std::int64_t> (0, (h - 1) * hop);
            const auto end = std::min (frames, (h + 1) * hop);
            onsets.push_back ({ h == 0 ? 0 : attackFrame (audio, begin, end, sampleRate), rise });
            lastHop = h;
        }

        if (onsets.size() > static_cast<std::size_t> (model::kMaxSlices))
        {
            std::stable_sort (onsets.begin(), onsets.end(), [] (const Onset& a, const Onset& b) { return a.rise > b.rise; });
            onsets.resize (model::kMaxSlices);
        }

        std::vector<std::int64_t> result;

        for (const auto& o : onsets)
            result.push_back (o.frame);

        std::sort (result.begin(), result.end());
        result.erase (std::unique (result.begin(), result.end()), result.end());
        return result;
    }

    int applyTransientSlices (model::SampleSetup& setup, const render::MultiChannelBuffer& audio,
                              double sampleRate, float thresholdDb)
    {
        const float db = model::clampTransientDb (thresholdDb);
        const auto frames = audio.numFrames();
        setup.points.clear();
        setup.slices = 0;
        setup.transientDb = db;

        if (db <= 0.0f || frames <= 0)
            return 0;

        const auto onsets = detectTransients (audio, sampleRate, db);
        const auto fraction = [&] (std::int64_t f) { return static_cast<float> (static_cast<double> (f) / static_cast<double> (frames)); };

        for (std::size_t i = 0; i < onsets.size(); ++i)
        {
            model::Slice slice;
            slice.start = fraction (onsets[i]);
            slice.end = i + 1 < onsets.size() ? fraction (onsets[i + 1]) : 1.0f;
            setup.points.push_back (slice);
        }

        setup = model::normaliseSetup (setup);
        return setup.slices;
    }

    float transientDbToKnob (float db) noexcept
    {
        const float d = model::clampTransientDb (db);

        if (d <= 0.0f)
            return 0.0f;

        const float t = (d - model::kMinTransientDb) / (model::kMaxTransientDb - model::kMinTransientDb);
        return kTransientKnobOff + t * (1.0f - kTransientKnobOff);
    }

    float knobToTransientDb (float position) noexcept
    {
        if (! (position >= kTransientKnobOff)) // NaN compris
            return 0.0f;

        const float t = std::min ((position - kTransientKnobOff) / (1.0f - kTransientKnobOff), 1.0f);
        const float db = model::kMinTransientDb + t * (model::kMaxTransientDb - model::kMinTransientDb);
        return model::clampTransientDb (std::round (db * 2.0f) / 2.0f);
    }

    std::string formatTransientDb (float db)
    {
        const float d = model::clampTransientDb (db);

        if (d <= 0.0f)
            return "OFF";

        char text[16] {};
        std::snprintf (text, sizeof (text), "%.1fdB", d);
        return text;
    }
}
