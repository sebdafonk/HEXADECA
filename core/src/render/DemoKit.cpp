#include <decatrack/core/render/DemoKit.h>
#include <decatrack/core/render/WavFile.h>
#include <decatrack/core/voice/VoiceMath.h>

#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <system_error>

namespace decatrack::render
{
    namespace
    {
        constexpr double kHalfPi = 1.5707963267948966;

        struct Partial
        {
            double ratio = 0.0; // fréquence / fréquence de base (0 : absent)
            double level = 0.0;
        };

        // Recette d'un son : partiels sinusoïdaux (fréquence de base qui glisse de baseHz + sweepHz
        // vers baseHz), plus un bruit (filtré passe-haut ou non, rafales pour le clap).
        struct Recipe
        {
            const char* name;
            double seconds;
            double baseHz, sweepHz, sweepTau;
            double toneTau;
            std::array<Partial, 3> partials;
            double noiseTau, noiseLevel;
            bool highpassNoise;
            int bursts;          // rafales de bruit espacées de burstSpacing (clap)
            double burstSpacing;
        };

        constexpr Recipe kRecipes[] = {
            { "Kick", 0.45, 50.0, 100.0, 0.03, 0.12, { { { 1.0, 0.9 } } }, 0.0, 0.0, false, 1, 0.0 },
            { "Snare", 0.30, 185.0, 0.0, 0.0, 0.04, { { { 1.0, 0.45 } } }, 0.08, 0.5, true, 1, 0.0 },
            { "ClosedHat", 0.08, 0.0, 0.0, 0.0, 0.0, {}, 0.015, 0.5, true, 1, 0.0 },
            { "Bass", 0.50, 55.0, 0.0, 0.0, 0.25, { { { 1.0, 0.5 }, { 2.0, 0.25 }, { 3.0, 0.12 } } }, 0.0, 0.0, false, 1, 0.0 },
            { "Clap", 0.30, 0.0, 0.0, 0.0, 0.0, {}, 0.012, 0.6, true, 3, 0.011 },
            { "OpenHat", 0.40, 0.0, 0.0, 0.0, 0.0, {}, 0.12, 0.35, true, 1, 0.0 },
            { "Tom", 0.40, 140.0, 60.0, 0.05, 0.15, { { { 1.0, 0.8 } } }, 0.0, 0.0, false, 1, 0.0 },
            { "Rim", 0.06, 1700.0, 0.0, 0.0, 0.008, { { { 1.0, 0.5 } } }, 0.004, 0.4, true, 1, 0.0 },
            { "Bell", 0.35, 540.0, 0.0, 0.0, 0.09, { { { 1.0, 0.3 }, { 1.4815, 0.25 } } }, 0.0, 0.0, false, 1, 0.0 },
            { "Blip", 0.25, 880.0, 0.0, 0.0, 0.07, { { { 1.0, 0.45 }, { 2.0, 0.15 } } }, 0.0, 0.0, false, 1, 0.0 },
        };

        constexpr int kNumRecipes = static_cast<int> (sizeof (kRecipes) / sizeof (kRecipes[0]));

        // sin (2 pi cycles), déterministe : réduction au premier quadrant.
        double sineOfCycles (double cycles) noexcept
        {
            const double x = (cycles - std::floor (cycles)) * 4.0;
            const auto quadrant = static_cast<int> (x);
            const double f = x - quadrant;

            switch (quadrant)
            {
                case 0:  return voice::deterministicSin (f * kHalfPi);
                case 1:  return voice::deterministicSin ((1.0 - f) * kHalfPi);
                case 2:  return -voice::deterministicSin (f * kHalfPi);
                default: return -voice::deterministicSin ((1.0 - f) * kHalfPi);
            }
        }

        // Décroissance exponentielle par échantillon (multiplicateur), 1 si tau est nul.
        double decayFactor (double tau) noexcept
        {
            return tau > 0.0 ? voice::deterministicExp (-1.0 / (tau * kDemoKitSampleRate)) : 1.0;
        }

        MultiChannelBuffer synthesize (const Recipe& recipe)
        {
            const auto frames = static_cast<std::int64_t> (recipe.seconds * kDemoKitSampleRate);
            MultiChannelBuffer buffer (1, frames);
            float* out = buffer.channel (0);

            const double toneDecay = decayFactor (recipe.toneTau);
            const double sweepDecay = decayFactor (recipe.sweepTau);
            const double noiseDecay = decayFactor (recipe.noiseTau);
            const auto burstFrames = static_cast<std::int64_t> (recipe.burstSpacing * kDemoKitSampleRate);
            const auto fadeFrames = static_cast<std::int64_t> (0.002 * kDemoKitSampleRate);

            double toneEnv = 1.0, sweepEnv = 1.0, noiseEnv = 1.0, phase = 0.0, previousNoise = 0.0;
            std::uint32_t seed = 0x9e3779b9u;

            for (std::int64_t k = 0; k < frames; ++k)
            {
                double tone = 0.0;

                for (const auto& p : recipe.partials)
                    if (p.ratio > 0.0)
                        tone += p.level * sineOfCycles (phase * p.ratio);

                seed ^= seed << 13;
                seed ^= seed >> 17;
                seed ^= seed << 5;
                const double white = static_cast<double> (seed) / 2147483648.0 - 1.0;
                const double noise = recipe.highpassNoise ? 0.5 * (white - previousNoise) : white;
                previousNoise = white;

                if (burstFrames > 0 && k > 0 && k % burstFrames == 0 && k / burstFrames < recipe.bursts)
                    noiseEnv = 1.0;

                double value = tone * toneEnv + noise * noiseEnv * recipe.noiseLevel;

                if (k >= frames - fadeFrames) // fin sans clic
                    value *= static_cast<double> (frames - k) / static_cast<double> (fadeFrames);

                out[k] = static_cast<float> (value);

                phase += (recipe.baseHz + recipe.sweepHz * sweepEnv) / kDemoKitSampleRate;
                phase -= std::floor (phase);
                toneEnv *= toneDecay;
                sweepEnv *= sweepDecay;
                noiseEnv *= noiseDecay;
            }

            return buffer;
        }
    }

    namespace
    {
        // Plusieurs instances (ou processus) peuvent écrire le kit en même temps : le contenu est
        // toujours le même, on ne réécrit qu'un fichier absent ou différent, via un fichier
        // temporaire renommé (un lecteur ne voit jamais un fichier à moitié écrit).
        bool writeIfDifferent (const std::filesystem::path& file, const std::vector<std::uint8_t>& bytes)
        {
            if (readBinaryFile (file) == bytes)
                return true;

            static std::atomic<unsigned> counter { 0 };
            const auto unique = std::to_string (std::chrono::steady_clock::now().time_since_epoch().count())
                              + "-" + std::to_string (counter.fetch_add (1));
            auto temporary = file;
            temporary += "." + unique + ".tmp";

            if (! writeBinaryFile (temporary, bytes))
                return false;

            std::error_code error;
            std::filesystem::rename (temporary, file, error);

            if (error)
                std::filesystem::remove (temporary, error);

            return readBinaryFile (file) == bytes;
        }
    }

    DemoSound makeDemoSound (int track)
    {
        const auto& recipe = kRecipes[(track % kNumRecipes + kNumRecipes) % kNumRecipes];
        return { recipe.name, synthesize (recipe) };
    }

    std::vector<std::filesystem::path> writeDemoKit (const std::filesystem::path& folder)
    {
        std::error_code error;
        std::filesystem::create_directories (folder, error);

        std::vector<std::filesystem::path> files;

        for (int t = 0; t < kNumTracks; ++t)
        {
            const auto sound = makeDemoSound (t);
            char name[64] {};
            std::snprintf (name, sizeof (name), "T%02d-%s.wav", t + 1, sound.name.c_str());

            const auto file = folder / name;
            const auto bytes = encodeWav (sound.audio, 0, 1, static_cast<int> (kDemoKitSampleRate), WavSampleFormat::Float32);

            if (! writeIfDifferent (file, bytes))
                return {};

            files.push_back (file);
        }

        return files;
    }

    void useDemoKit (model::Project& project, int bank, int pattern)
    {
        auto& part = project.editPart (bank, project.pattern (bank, pattern).partIndex);

        for (int t = 0; t < kNumTracks; ++t)
        {
            part.track (t).machine = model::MachineType::Flex;
            part.track (t).sampleSlot = t;
        }
    }

    void applyDemoMix (model::Project& project)
    {
        using model::TrackRouting;
        project.setMasterLevel (-3.0f);
        project.setTrackMix (0, { .levelDb = -2.0f });
        project.setTrackMix (1, { .levelDb = -6.0f, .balance = 0.5f, .tap = model::SeparateTap::PreFader });
        project.setTrackMix (2, { .balance = -0.6f, .routing = TrackRouting::Separate });
        project.setTrackMix (3, { .levelDb = 3.0f, .routing = TrackRouting::Main });
        project.setTrackMix (6, { .mute = true });
    }
}
