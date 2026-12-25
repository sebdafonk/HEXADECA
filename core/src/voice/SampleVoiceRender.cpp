#include <decatrack/core/voice/SampleVoice.h>

#include <algorithm>
#include <cmath>

// Rendu de SampleVoice : lecteurs de trames Flex / Static, lecture directe et time-stretch.
// Préparation et note : SampleVoice.cpp.
namespace decatrack::voice
{
    // ------------------------------------------------------------------ lecteurs de trames

    // Trames d'un sample Flex (SampleData) ou d'un recorder, lues directement en mémoire.
    struct FlexReader
    {
        const SampleVoice& voice;
        const float* channels[2]; // mono : deux fois le même
        std::int64_t numFrames;

        void prepareFor (std::int64_t) noexcept {}

        float frame (int channel, std::int64_t v) const noexcept
        {
            if (v < 0 || (! voice.zone.loop && v >= voice.zone.length))
                return 0.0f;

            const auto f = voice.zone.fileFrame (v);

            if (f >= numFrames)
                return 0.0f; // sample remplacé par un plus court pendant la note

            return channels[channel][f];
        }
    };

    // Trames d'un sample Static, tirées du flux dans l'anneau de la voix.
    struct StaticReader
    {
        SampleVoice& voice;

        void prepareFor (std::int64_t lastNeeded) noexcept { voice.fillRing (lastNeeded); }

        float frame (int channel, std::int64_t v) const noexcept
        {
            if (v < 0 || (! voice.zone.loop && v >= voice.zone.length) || v < voice.ringEnd - SampleVoice::kRingFrames)
                return 0.0f; // la dernière garde : trame déjà sortie de l'anneau (grain trop en arrière)

            return voice.ringFrame (channel, v);
        }
    };

    Playhead SampleVoice::playhead() const noexcept
    {
        if (! active || sourceFrames <= 0 || zone.length <= 0)
            return {};

        const auto v = zone.loop ? index : std::min (index, zone.length - 1);

        return { true, kind == SourceKind::Static, zone.readsBackwards (v), slot,
                 static_cast<float> (static_cast<double> (zone.fileFrame (v)) / static_cast<double> (sourceFrames)) };
    }

    float SampleVoice::ringFrame (int channel, std::int64_t v) const noexcept
    {
        const auto offset = static_cast<std::size_t> (v & (kRingFrames - 1));
        return ring[static_cast<std::size_t> (channel) * kRingFrames + offset];
    }

    void SampleVoice::fillRing (std::int64_t lastNeeded) noexcept
    {
        const auto limit = zone.loop ? lastNeeded : std::min (lastNeeded, zone.length - 1);

        while (ringEnd <= limit)
        {
            const auto offset = static_cast<int> (ringEnd & (kRingFrames - 1));
            const std::int64_t left = zone.loop ? kRingChunk : zone.length - ringEnd;
            const auto n = static_cast<int> (std::min<std::int64_t> ({ kRingChunk, kRingFrames - offset, left }));
            float* dest[kMaxSampleChannels] = { ring.data() + offset, ring.data() + kRingFrames + offset };

            stream->read (dest, kMaxSampleChannels, n);
            ringEnd += n;
        }
    }

    void SampleVoice::render (const sample::SampleSlotTable& slots, float* left, float* right, int numSamples) noexcept
    {
        if (! active)
            return;

        if (kind == SourceKind::Flex && isRecorderSlot (slot))
        {
            if (recorders != nullptr && recorders[recorderOfSlot (slot)].channels[0] != nullptr)
            {
                const auto& buffer = recorders[recorderOfSlot (slot)];
                FlexReader reader { *this, { buffer.channels[0], buffer.channels[1] }, buffer.numFrames };
                renderWith (reader, left, right, numSamples);
                return;
            }
        }
        else if (kind == SourceKind::Flex)
        {
            if (const auto* data = slots.flexSample (slot))
            {
                FlexReader reader { *this,
                                    { data->audio.channel (0), data->audio.channel (std::min (1, data->numChannels() - 1)) },
                                    data->numFrames() };
                renderWith (reader, left, right, numSamples);
                return;
            }
        }
        else if (slots.staticSample (slot) != nullptr && stream != nullptr)
        {
            StaticReader reader { *this };
            renderWith (reader, left, right, numSamples);
            return;
        }

        stop(); // slot vidé pendant la note
    }

    template <typename FrameReader>
    void SampleVoice::renderWith (FrameReader& reader, float* left, float* right, int numSamples) noexcept
    {
        if (stretching)
        {
            renderStretched (reader, left, right, numSamples);
            return;
        }

        for (int i = 0; i < numSamples; ++i)
        {
            if (elapsed == gate)
                adsr.noteOff();

            reader.prepareFor (index + 2);

            const auto t = static_cast<float> (fraction);
            const float l = hermite (reader.frame (0, index - 1), reader.frame (0, index),
                                     reader.frame (0, index + 1), reader.frame (0, index + 2), t);
            const float r = hermite (reader.frame (1, index - 1), reader.frame (1, index),
                                     reader.frame (1, index + 1), reader.frame (1, index + 2), t);

            if (! applyGain (l, r, left, right, i))
            {
                stop();
                return;
            }
        }
    }

    template <typename FrameReader>
    void SampleVoice::renderStretched (FrameReader& reader, float* left, float* right, int numSamples) noexcept
    {
        for (int i = 0; i < numSamples; ++i)
        {
            if (elapsed == gate)
                adsr.noteOff();

            if (grains.grainDue())
                grains.launch (alignedGrainStart (reader, static_cast<double> (index) + fraction));

            reader.prepareFor (static_cast<std::int64_t> (std::floor (grains.highest())) + 2);

            float l = 0.0f, r = 0.0f;

            for (int g = 0; g < 2; ++g)
            {
                const float w = grains.weight (g);

                if (w == 0.0f)
                    continue;

                const double position = grains.grain (g).position;
                const double whole = std::floor (position);
                const auto at = static_cast<std::int64_t> (whole);
                const auto t = static_cast<float> (position - whole);
                l += w * hermite (reader.frame (0, at - 1), reader.frame (0, at), reader.frame (0, at + 1), reader.frame (0, at + 2), t);
                r += w * hermite (reader.frame (1, at - 1), reader.frame (1, at), reader.frame (1, at + 1), reader.frame (1, at + 2), t);
            }

            grains.advance();

            if (! applyGain (l, r, left, right, i))
            {
                stop();
                return;
            }
        }
    }

    // Départ du nouveau grain : la position de la note (ideal), décalée d'un nombre entier de trames
    // pour que le grain prolonge au mieux l'ancien (somme des canaux, trames entières).
    template <typename FrameReader>
    double SampleVoice::alignedGrainStart (FrameReader& reader, double ideal) noexcept
    {
        const auto& previous = grains.newestGrain();

        if (pitchStep == step || ! previous.active)
            return ideal; // les grains lisent déjà la suite exacte de la note

        const double span = static_cast<double> (kAlignPoints * kAlignStride) * pitchStep;
        const double furthest = std::max (ideal + kAlignRange, previous.position) + span;
        reader.prepareFor (static_cast<std::int64_t> (std::floor (furthest)) + 1);

        const auto mono = [&reader] (double position) noexcept
        {
            const auto at = static_cast<std::int64_t> (std::floor (position));
            return reader.frame (0, at) + reader.frame (1, at);
        };

        float reference[kAlignPoints];
        double referenceEnergy = 0.0;

        for (int k = 0; k < kAlignPoints; ++k)
        {
            reference[k] = mono (previous.position + static_cast<double> (k * kAlignStride) * pitchStep);
            referenceEnergy += static_cast<double> (reference[k]) * reference[k];
        }

        if (referenceEnergy <= 0.0)
            return ideal; // silence : rien à aligner

        // Ordre 0, +1, -1, +2, -2... et comparaison stricte : à score égal, le plus petit décalage.
        double best = ideal;
        double bestScore = -1.0e300;

        for (int n = 0; n <= 2 * kAlignRange; ++n)
        {
            const double offset = (n & 1) != 0 ? static_cast<double> ((n + 1) / 2) : -static_cast<double> (n / 2);
            const double start = ideal + offset;
            double dot = 0.0, energy = 0.0;

            for (int k = 0; k < kAlignPoints; ++k)
            {
                const double x = mono (start + static_cast<double> (k * kAlignStride) * pitchStep);
                dot += x * reference[k];
                energy += x * x;
            }

            // Corrélation normalisée, comparée au carré (signe gardé) : pas de racine carrée.
            const double score = energy > 0.0 ? (dot >= 0.0 ? dot * dot : -dot * dot) / energy : 0.0;

            if (score > bestScore)
            {
                bestScore = score;
                best = start;
            }
        }

        return best;
    }

    // Gain (enveloppe, fondus), mixage dans la sortie, puis avance d'un échantillon de la note.
    // false : la note est finie (fondu de sortie terminé, fin de zone sans boucle, enveloppe éteinte).
    bool SampleVoice::applyGain (float l, float r, float* left, float* right, int i) noexcept
    {
        double gain = adsr.next();

        if (fadeRemaining >= 0)
            gain *= static_cast<double> (fadeRemaining) / static_cast<double> (declickSamples);

        if (! zone.loop)
        {
            const double remaining = static_cast<double> (zone.length - index) - fraction;

            if (remaining < endFadeFrames)
                gain *= remaining / endFadeFrames;
        }

        const float g = static_cast<float> (gain) * volume * sliceGain; // gain 1 : inchangé
        left[i] += l * g * pan.left;
        right[i] += r * g * pan.right;

        if (rampRemaining > 0)
            stepRamp();

        ++elapsed;
        fraction += step;
        const double whole = std::floor (fraction);
        index += static_cast<std::int64_t> (whole);
        fraction -= whole;

        const bool fadeDone = fadeRemaining >= 0 && --fadeRemaining < 0;
        return ! (fadeDone || (! zone.loop && index >= zone.length) || ! adsr.isActive());
    }
}
