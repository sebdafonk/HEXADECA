#include <decatrack/core/render/SamplerProcessor.h>
#include <decatrack/core/seq/TrigParams.h>

#include <algorithm>
#include <cmath>

// Recorders du moteur (module 2.9) : trigs d'enregistrement, touches REC, écriture des tampons.
namespace decatrack::render
{
    namespace
    {
        using model::ParamId;

        // Aucun p-lock. Construit au chargement : un vecteur vide alloue en Debug sous MSVC.
        const model::Step kNoRecordLocks {};

        struct RecordSettings
        {
            model::LoopQuantize quantize = model::LoopQuantize::Pattern;
            live::RecorderSetup setup;
        };

        RecordSettings recordSettings (const model::TrackSound& sound, const model::Step& step, double samplesPerStep) noexcept
        {
            const auto rounded = [&] (ParamId id, int max)
            {
                return std::clamp (static_cast<int> (seq::lockedOrBase (step, sound, id) + 0.5f), 0, max);
            };

            const auto frames = [&] (ParamId id) { return std::llround (rounded (id, model::kMaxSteps) * samplesPerStep); };

            RecordSettings s;
            s.quantize = static_cast<model::LoopQuantize> (rounded (ParamId::RecQuant, model::kNumLoopQuantizes - 1));
            s.setup.input = static_cast<model::InputSource> (rounded (ParamId::RecSource, model::kNumRecInputSources - 1));
            s.setup.internalSource = rounded (ParamId::RecSource2, kNumTracks + 1);
            s.setup.lengthFrames = frames (ParamId::RecLength);
            s.setup.fadeInFrames = frames (ParamId::RecFadeIn);
            s.setup.fadeOutFrames = frames (ParamId::RecFadeOut);
            s.setup.mode = static_cast<model::RecTrigMode> (rounded (ParamId::RecTrig, model::kNumRecTrigModes - 1));
            return s;
        }
    }

    void SamplerProcessor::prepareRecorders()
    {
        recorders.prepare (sampleRate, maxRecordSeconds);

        for (auto& v : voices)
            v.setRecorders (recorders.views());
    }

    void SamplerProcessor::beginRecorderBlock (const Transport& transport) noexcept
    {
        recorders.beginBlock (loopClock (blockClock, liveRelocated),
                              transport.justStarted() || transport.jumped(), transport.justStopped());
    }

    // Touches REC : réglages de la part du pattern en cours, à la position du crossfader.
    void SamplerProcessor::takeRecorderCommands() noexcept
    {
        live::RecorderRack::Request request;

        while (recorders.popCommand (request))
        {
            const int track = request.track;
            const auto& pattern = seq::patternOfId (*project, livePattern);
            const auto& part = project->part (model::bankOfId (livePattern), pattern.partIndex);
            auto sound = part.track (track);
            model::morphSound (model::activeScenes (part, project->sceneMute), track, crossfade.at (blockClock), sound);

            const auto s = recordSettings (sound, kNoRecordLocks, samplesPerQuarter * pattern.stepPpq());
            recorders.command (track, request.command, loopClock (blockClock, liveRelocated), s.quantize, s.setup);
        }
    }

    void SamplerProcessor::triggerRecorder (const seq::TrigEvent& event) noexcept
    {
        recorders.start (event.track, recordSettings (*event.sound, *event.step, event.samplesPerStep).setup);
    }

    void SamplerProcessor::Listener::onRecordTrig (const seq::TrigEvent& event) noexcept
    {
        processor.renderSegment (*output, position, event.offset);
        position = std::max (position, event.offset);
        processor.triggerRecorder (event);
    }

    int SamplerProcessor::runRecorders (int start, int numSamples) noexcept
    {
        const auto writing = recorders.writingTracks();

        if (writing == 0)
            return numSamples;

        for (const auto& v : voices)
            if ((v.recordersRead() & writing) != 0)
            {
                numSamples = 1;
                break;
            }

        const float *a = nullptr, *b = nullptr, *c = nullptr, *d = nullptr;
        rack.input (0, start, numSamples, a, b);
        rack.input (1, start, numSamples, c, d);
        recorders.process (blockClock + start, a, b, numSamples, nullptr, c, d);
        return numSamples;
    }

    // Recorders à source interne : après le mixage du morceau, qui est dans capture.
    void SamplerProcessor::runInternalRecorders (int start, int numSamples) noexcept
    {
        std::array<const float*, 2 * (kNumTracks + 1)> sources {};

        for (std::size_t c = 0; c < sources.size(); ++c)
            sources[c] = capture.data() + c * static_cast<std::size_t> (scratchFrames);

        const float *a = nullptr, *b = nullptr, *c = nullptr, *d = nullptr;
        rack.input (0, start, numSamples, a, b);
        rack.input (1, start, numSamples, c, d);
        recorders.process (blockClock + start, a, b, numSamples, sources.data(), c, d);
    }

    void SamplerProcessor::captureSource (int source, const float* left, const float* right, int numSamples) noexcept
    {
        const auto at = 2 * static_cast<std::size_t> (source) * static_cast<std::size_t> (scratchFrames);
        std::copy (left, left + numSamples, capture.begin() + static_cast<std::ptrdiff_t> (at));
        std::copy (right, right + numSamples, capture.begin() + static_cast<std::ptrdiff_t> (at + static_cast<std::size_t> (scratchFrames)));
    }
}
