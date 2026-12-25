#include <decatrack/core/model/SceneMorph.h>

#include <decatrack/core/fx/FxMath.h>
#include <decatrack/core/fx/Svf.h>

#include <algorithm>

namespace decatrack::model
{
    namespace
    {
        // Ordre des locks d'une scène : piste, puis paramètre.
        int lockKey (int track, ParamId param) noexcept { return track * kNumTrackParams + paramIndex (param); }
        int lockKey (const SceneLock& lock) noexcept { return lockKey (lock.track, lock.param); }

        template <typename Locks>
        auto lowerBound (Locks& locks, int key) noexcept
        {
            return std::lower_bound (locks.begin(), locks.end(), key,
                                     [] (const SceneLock& l, int k) { return lockKey (l) < k; });
        }

        bool isValidTarget (int track, ParamId param) noexcept
        {
            return track >= 0 && track < kNumTracks && isValidParam (paramIndex (param));
        }

        // Interpolation exponentielle : le crossfader suit la course de l'encodeur.
        bool isExponentialParam (ParamId id) noexcept
        {
            return id == ParamId::FilterFreq || id == ParamId::EqLowFreq
                   || id == ParamId::EqMidFreq || id == ParamId::EqHighFreq;
        }

        float lockOr (const Scene* scene, int track, ParamId id, float fallback) noexcept
        {
            const auto* lock = scene != nullptr ? scene->find (track, id) : nullptr;
            return lock != nullptr ? lock->value : fallback;
        }
    }

    // ---- Scene ----------------------------------------------------------------------------------

    const SceneLock* Scene::find (int track, ParamId param) const noexcept
    {
        const auto it = lowerBound (locks, lockKey (track, param));
        return it != locks.end() && it->track == track && it->param == param ? &*it : nullptr;
    }

    bool Scene::usesTrack (int track) const noexcept
    {
        const auto it = lowerBound (locks, lockKey (track, ParamId::Pitch));
        return it != locks.end() && it->track == track;
    }

    bool Scene::set (int track, ParamId param, float value)
    {
        if (! isValidTarget (track, param))
            return false;

        const SceneLock lock { static_cast<std::uint8_t> (track), param, clampParam (param, value) };
        const auto it = lowerBound (locks, lockKey (lock));

        if (it != locks.end() && lockKey (*it) == lockKey (lock))
        {
            if (it->value == lock.value)
                return false;

            it->value = lock.value;
            return true;
        }

        locks.insert (it, lock);
        return true;
    }

    bool Scene::remove (int track, ParamId param)
    {
        if (! isValidTarget (track, param) || find (track, param) == nullptr)
            return false;

        locks.erase (lowerBound (locks, lockKey (track, param)));
        return true;
    }

    bool Scene::removeTrack (int track)
    {
        return std::erase_if (locks, [track] (const SceneLock& l) { return l.track == track; }) > 0;
    }

    // ---- Interpolation --------------------------------------------------------------------------

    bool isDiscreteParam (ParamId id) noexcept
    {
        if (id == ParamId::Loop || id == ParamId::Slice || id == ParamId::SliceCount || id == ParamId::Stretch || id == ParamId::FilterType
            || id == ParamId::InSource || id == ParamId::InSource2 || id == ParamId::LoopQuant || id == ParamId::LoopMonitor || id == ParamId::Freeze
            || id == ParamId::RateMode || id == ParamId::RecSource || (id >= ParamId::RecTrig && id <= ParamId::RecLoop)
            || id == ParamId::RecSource2 || (id >= ParamId::LoopPlayQuant && id <= ParamId::LoopOp))
            return true;

        if (isFxParam (id))
            return fxKnobOf (id) < 0; // le type

        if (isLfoParam (id) && ! isLfoDesignParam (id))
        {
            const auto field = lfoField (id);
            return field != LfoField::Speed && field != LfoField::Depth && field != LfoField::Phase;
        }

        return false;
    }

    float sceneBlend (ParamId id, float a, float b, float position) noexcept
    {
        if (a == b || position <= 0.0f)
            return a;

        if (position >= 1.0f)
            return b;

        if (isDiscreteParam (id))
            return position < 0.5f ? a : b;

        if (isExponentialParam (id) && a > 0.0f && b > 0.0f)
        {
            const double octaves = fx::log2Deterministic (static_cast<double> (b) / a) * position;
            return static_cast<float> (a * fx::exp2Deterministic (octaves));
        }

        return a + (b - a) * position;
    }

    // ---- Son d'une piste ------------------------------------------------------------------------

    SceneSides activeScenes (const Part& part, const SceneMutes& muted) noexcept
    {
        SceneSides sides;

        if (! muted[kSceneSideA])
            sides.a = &part.sceneOn (kSceneSideA);

        if (! muted[kSceneSideB])
            sides.b = &part.sceneOn (kSceneSideB);

        return sides;
    }

    ParamMask sceneParams (const SceneSides& sides, int track) noexcept
    {
        ParamMask mask;

        for (const auto* scene : { sides.a, sides.b })
            if (scene != nullptr)
                for (const auto& lock : scene->locks)
                    if (lock.track == track)
                        mask.set (static_cast<std::size_t> (paramIndex (lock.param)));

        return mask;
    }

    float morphedParam (const TrackSound& base, const SceneSides& sides, int track, ParamId id, float position) noexcept
    {
        const float own = base.param (id);
        const float a = lockOr (sides.a, track, id, own);
        const float b = lockOr (sides.b, track, id, own);

        if (const int slot = fxSlotOf (id); slot >= 0 && fxKnobOf (id) >= 0)
        {
            const auto type = fxTypeParam (slot);
            const float ownType = base.param (type);

            if (lockOr (sides.a, track, type, ownType) != lockOr (sides.b, track, type, ownType))
                return position < 0.5f ? a : b;
        }

        return sceneBlend (id, a, b, position);
    }

    bool morphSound (const SceneSides& sides, int track, float position, TrackSound& sound) noexcept
    {
        if (! sides.uses (track))
            return false;

        const auto mask = sceneParams (sides, track);
        const auto base = sound;

        for (int p = 0; p < kNumTrackParams; ++p)
            if (mask.test (static_cast<std::size_t> (p)))
                sound.params[static_cast<std::size_t> (p)] = morphedParam (base, sides, track, static_cast<ParamId> (p), position);

        return true;
    }
}
