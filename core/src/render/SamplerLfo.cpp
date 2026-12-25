#include <decatrack/core/render/SamplerProcessor.h>
#include <decatrack/core/seq/TrigParams.h>

#include "ParamApply.h"

#include <algorithm>

// LFO du moteur (module 2.5) : réglages tirés de la part et des p-locks, horloge, modulations.
namespace decatrack::render
{
    namespace
    {
        using model::LfoField;
        using model::ParamId;

        template <typename Enum>
        Enum toEnum (float value, int count) noexcept
        {
            const int i = static_cast<int> (value + 0.5f);
            return static_cast<Enum> (i < 0 ? 0 : (i >= count ? count - 1 : i));
        }

    }

    // Range la valeur d'un paramètre de LFO (ou du designer) dans les réglages.
    bool detail::applyLfoParam (mod::TrackLfoParams& p, ParamId id, float value) noexcept
    {
        if (! model::isLfoParam (id))
            return false;

        if (model::isLfoDesignParam (id))
        {
            p.design[static_cast<std::size_t> (model::paramIndex (id) - model::paramIndex (ParamId::LfoDesign1))] = value;
            return true;
        }

        const int lfo = (model::paramIndex (id) - model::paramIndex (ParamId::Lfo1Speed)) / model::kLfoParamsPerLfo;
        auto& s = p.lfos[static_cast<std::size_t> (lfo)];

        switch (model::lfoField (id))
        {
            case LfoField::Speed: s.speed = value; break;
            case LfoField::Mult:  s.mult = toEnum<int> (value, mod::kNumLfoMults); break;
            case LfoField::Depth: s.depth = value; break;
            case LfoField::Dest:  s.dest = toEnum<mod::LfoDest> (value, mod::kNumLfoDests); break;
            case LfoField::Wave:  s.wave = toEnum<mod::LfoWave> (value, mod::kNumLfoWaves); break;
            case LfoField::Trig:  s.trig = toEnum<mod::LfoTrigMode> (value, mod::kNumLfoTrigModes); break;
            case LfoField::Phase: s.phase = value; break;
        }

        return true;
    }

    mod::TrackLfoParams SamplerProcessor::lfoParams (const model::TrackSound& sound, const model::Step& step) noexcept
    {
        mod::TrackLfoParams p;
        p.midi = model::isMidiMachine (sound.machine);

        for (int id = model::paramIndex (ParamId::Lfo1Speed); id <= model::paramIndex (ParamId::LfoDesign16); ++id)
            detail::applyLfoParam (p, static_cast<ParamId> (id), seq::lockedOrBase (step, sound, static_cast<ParamId> (id)));

        return p;
    }

    std::optional<mod::TrackLfoParams> SamplerProcessor::lockTrigLfoParams (const mod::TrackLfoParams& current,
                                                                           const model::Step& step) noexcept
    {
        auto p = current;
        bool changed = false;

        for (const auto& lock : step.locks)
            changed = detail::applyLfoParam (p, lock.param, lock.value) || changed;

        return changed ? std::optional<mod::TrackLfoParams> (p) : std::nullopt;
    }

    void SamplerProcessor::beginLfoBlock (const Transport& transport) noexcept
    {
        const double bpm = transport.getBpm();

        // Position musicale : ancre reprise seulement au départ, à un saut ou à un changement de
        // tempo ; entre-temps ppq = ancre + échantillons / échantillons par noire (pas de dérive
        // selon la taille des blocs). À l'arrêt, la position est figée.
        if (! transport.isPlaying())
        {
            ppqMoving = false;
            anchorPpq = transport.getBlockStartPpq();
            anchorSample = blockClock;
        }
        else if (! ppqMoving || transport.justStarted() || transport.jumped() || bpm != lfoBpm)
        {
            ppqMoving = true;
            anchorPpq = transport.getBlockStartPpq();
            anchorSample = blockClock;
            samplesPerQuarter = transport.getSamplesPerQuarter();
        }

        if (bpm != lfoBpm)
        {
            lfoBpm = bpm;
            const auto now = lfoTime (blockClock);

            for (auto& trackLfos : lfos)
                trackLfos.retime (now);
        }
    }

    mod::LfoTime SamplerProcessor::lfoTime (std::int64_t sample) const noexcept
    {
        mod::LfoTime t;
        t.sample = sample;
        t.ppq = ppqMoving && samplesPerQuarter > 0.0 ? anchorPpq + static_cast<double> (sample - anchorSample) / samplesPerQuarter
                                                     : anchorPpq;
        t.bpm = lfoBpm > 0.0 ? lfoBpm : tempo;
        t.sampleRate = sampleRate;
        return t;
    }

    bool SamplerProcessor::anyModulation() const noexcept
    {
        for (int t = 0; t < kNumTracks; ++t)
            if (lfos[static_cast<std::size_t> (t)].isActive() || modulated[static_cast<std::size_t> (t)])
                return true;

        return false;
    }

    void SamplerProcessor::applyModulation (int track, const mod::LfoOffsets& offsets, int rampSamples) noexcept
    {
        using mod::LfoDest;
        const auto index = static_cast<std::size_t> (track);

        voice::VoiceModulation v;
        v.pitch = mod::offset (offsets, LfoDest::Pitch);
        v.volume = static_cast<float> (mod::offset (offsets, LfoDest::Volume));
        v.pan = static_cast<float> (mod::offset (offsets, LfoDest::Pan));
        voices[index].setModulation (v, rampSamples);

        if ((liveMask & (std::uint32_t { 1 } << track)) != 0)
            rack.track (track).setModulation (v.volume, v.pan, rampSamples);

        fx::FxModulation f;
        f.cutoffOctaves = mod::offset (offsets, LfoDest::FilterFreq);
        f.resonance = mod::offset (offsets, LfoDest::FilterReso);
        f.envDepth = mod::offset (offsets, LfoDest::FilterEnv);
        f.eqGainDb = { mod::offset (offsets, LfoDest::EqLowGain), mod::offset (offsets, LfoDest::EqMidGain),
                       mod::offset (offsets, LfoDest::EqHighGain) };

        for (int s = 0; s < fx::kNumFxSlots; ++s)
            for (int k = 0; k < fx::kFxKnobs; ++k)
                f.slotKnobs[static_cast<std::size_t> (s)][static_cast<std::size_t> (k)] = mod::offset (offsets, mod::fxKnobDest (s, k));
        effects[index].setModulation (f, rampSamples);

        modulated[index] = lfos[index].isActive();
    }

    void SamplerProcessor::updateModulation (std::int64_t sample) noexcept
    {
        const auto now = lfoTime (sample);

        for (int t = 0; t < kNumTracks; ++t)
        {
            const auto& trackLfos = lfos[static_cast<std::size_t> (t)];

            if ((midiMask >> t & 1u) != 0) // machine MIDI : updateMidiControls
                continue;

            if (trackLfos.isActive() || modulated[static_cast<std::size_t> (t)])
                applyModulation (t, trackLfos.offsets (now), kControlInterval);
        }
    }

    void SamplerProcessor::triggerLfos (const seq::TrigEvent& event, voice::NoteParams& params) noexcept
    {
        using mod::LfoDest;
        auto& trackLfos = lfos[static_cast<std::size_t> (event.track)];
        const auto now = lfoTime (blockClock + event.offset);

        trackLfos.set (lfoParams (*event.sound, *event.step), now);
        trackLfos.trigger (now, static_cast<std::uint64_t> (event.tick));

        if (! trackLfos.isActive())
            return;

        // Destinations prises au départ de la note.
        const auto offsets = trackLfos.offsets (now);
        const double start = mod::offset (offsets, LfoDest::Start);
        const double length = mod::offset (offsets, LfoDest::Length);
        const double rate = mod::offset (offsets, LfoDest::Rate);

        if (start != 0.0)
            params.start = std::clamp (params.start + start, 0.0, 1.0);

        if (length != 0.0)
            params.length = std::clamp (params.length + length, 0.0, 1.0);

        if (rate != 0.0 && params.rate > 0.0) // RATE à 0 : la note ne part pas, la modulation n'y change rien
        {
            const double ratio = voice::semitoneRatio (12.0 * rate);

            if (params.rateIsPitch)
                params.pitchRate = std::clamp (params.pitchRate * ratio, voice::kMinRate, voice::kMaxRate);
            else
                params.rate = std::clamp (params.rate * ratio, voice::kMinRate, voice::kMaxRate);
        }
    }

    void SamplerProcessor::applyLockTrigLfos (const seq::TrigEvent& event) noexcept
    {
        auto& trackLfos = lfos[static_cast<std::size_t> (event.track)];
        const auto params = lockTrigLfoParams (trackLfos.params(), *event.step);

        if (! params)
            return;

        const auto now = lfoTime (blockClock + event.offset);
        trackLfos.set (*params, now);

        if (trackLfos.isActive() || modulated[static_cast<std::size_t> (event.track)])
            applyModulation (event.track, trackLfos.offsets (now), kControlInterval);
    }
}
