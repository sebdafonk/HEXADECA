#include <decatrack/core/render/SamplerProcessor.h>
#include <decatrack/core/seq/TrigParams.h>
#include <decatrack/core/voice/VoiceMath.h>
#include <decatrack/core/fx/FxMath.h>

#include "ParamApply.h"

#include <algorithm>

// Slide : les valeurs verrouillées sur un pas à slide ou sur le trig suivant de la piste glissent de
// l'une à l'autre, mises à jour sur la grille de contrôle (rendu indépendant de la taille des blocs).
namespace decatrack::render
{
    namespace
    {
        using model::ParamId;

        // Réglages continus qu'une note en cours peut suivre ; les choix (types, destinations) sautent.
        bool slidable (ParamId id) noexcept
        {
            if (id == ParamId::FilterType || id == ParamId::Fx1Type || id == ParamId::Fx2Type || id == ParamId::Freeze)
                return false;

            if (model::isLfoParam (id))
            {
                if (model::isLfoDesignParam (id))
                    return true;

                const auto field = model::lfoField (id);
                return field == model::LfoField::Speed || field == model::LfoField::Depth;
            }

            voice::LiveParams live;
            fx::TrackFxParams effect;
            return detail::applyLiveParam (live, id, 0.0f) || detail::applyFxParam (effect, id, 0.0f);
        }

        // Les fréquences glissent en octaves, les autres réglages en ligne droite.
        bool isFrequency (ParamId id) noexcept
        {
            return id == ParamId::FilterFreq || id == ParamId::FilterHighCut || id == ParamId::EqLowFreq
                   || id == ParamId::EqMidFreq || id == ParamId::EqHighFreq;
        }

        float between (ParamId id, float from, float to, double x) noexcept
        {
            if (x >= 1.0)
                return to;

            if (isFrequency (id) && from > 0.0f && to > 0.0f)
            {
                const double octaves = fx::log2Deterministic (static_cast<double> (to) / from);
                return static_cast<float> (from * voice::semitoneRatio (12.0 * octaves * x));
            }

            return static_cast<float> (from + (static_cast<double> (to) - from) * x);
        }
    }

    void SamplerProcessor::startSlide (const seq::TrigEvent& event) noexcept
    {
        auto& slide = slides[static_cast<std::size_t> (event.track)];

        if (event.countRepeat > 0) // TRIG COUNT : le même trig repart, son glissement continue
            return;

        slide.count = 0; // tout nouveau trig arrête le glissement précédent

        if (event.slideTo == nullptr)
            return;

        const auto add = [&] (ParamId id)
        {
            for (int i = 0; i < slide.count; ++i)
                if (slide.items[static_cast<std::size_t> (i)].id == id)
                    return;

            if (slide.count >= static_cast<int> (slide.items.size()) || ! slidable (id))
                return;

            const float from = seq::lockedOrBase (*event.step, *event.sound, id);
            const float to = seq::lockedOrBase (*event.slideTo, *event.sound, id);

            if (from != to)
                slide.items[static_cast<std::size_t> (slide.count++)] = { id, from, to };
        };

        for (const auto& lock : event.step->locks)
            add (lock.param);

        for (const auto& lock : event.slideTo->locks)
            add (lock.param);

        slide.start = blockClock + event.offset;
        slide.length = event.slideSamples;
    }

    bool SamplerProcessor::anySlide() const noexcept
    {
        return std::any_of (slides.begin(), slides.end(), [] (const Slide& s) { return s.count > 0; });
    }

    void SamplerProcessor::applySlides (std::int64_t sample) noexcept
    {
        for (int track = 0; track < kNumTracks; ++track)
        {
            const auto t = static_cast<std::size_t> (track);
            auto& slide = slides[t];

            if (slide.count == 0)
                continue;

            const double x = std::clamp (static_cast<double> (sample - slide.start) / static_cast<double> (slide.length), 0.0, 1.0);
            const auto* playing = voices[t].playingVoice();
            auto live = playing != nullptr ? playing->liveParams() : voice::LiveParams {};
            auto effectParams = effects[t].params();
            auto lfoSettings = lfos[t].params();
            bool liveChanged = false, effectChanged = false, lfoChanged = false;

            for (int i = 0; i < slide.count; ++i)
            {
                const auto& item = slide.items[static_cast<std::size_t> (i)];
                const float value = between (item.id, item.from, item.to, x);
                liveChanged = detail::applyLiveParam (live, item.id, value) || liveChanged;
                effectChanged = detail::applyFxParam (effectParams, item.id, value) || effectChanged;
                lfoChanged = detail::applyLfoParam (lfoSettings, item.id, value) || lfoChanged;
            }

            if (liveChanged && playing != nullptr)
                voices[t].applyLive (live);

            if (effectChanged)
                effects[t].set (effectParams, false);

            if (lfoChanged)
            {
                const auto now = lfoTime (sample);
                lfos[t].set (lfoSettings, now);

                if (lfos[t].isActive() || modulated[t])
                    applyModulation (track, lfos[t].offsets (now), kControlInterval);
            }

            if (x >= 1.0)
                slide.count = 0; // arrivé : le trig suivant prend la suite
        }
    }
}
