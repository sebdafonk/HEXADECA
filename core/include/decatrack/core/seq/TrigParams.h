#pragma once

#include "../model/Part.h"
#include "../model/Pattern.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace decatrack::seq
{
    // Valeurs d'un trig : p-lock du pas s'il existe, sinon valeur de la part. Partagées entre le
    // séquenceur (Gate, sortie MIDI) et les voix, pour que la note audio et la note MIDI d'un même
    // trig aient exactement la même durée. Tout est noexcept, sans allocation.

    // Note MIDI d'un trig sans Pitch : 60 (C3 ou C4 selon l'hôte).
    inline constexpr int kMidiBaseNote = 60;

    inline float lockedOrBase (const model::Step& step, const model::TrackSound& sound, model::ParamId id) noexcept
    {
        const auto* lock = step.findLock (id);
        return lock != nullptr ? lock->value : sound.param (id);
    }

    // Durée de la note en échantillons : Gate (en pas) x durée d'un pas ; au moins 1.
    inline std::int64_t gateSamples (const model::Step& step, const model::TrackSound& sound, double samplesPerStep) noexcept
    {
        const double gate = lockedOrBase (step, sound, model::ParamId::Gate);
        return std::max<std::int64_t> (1, std::llround (gate * samplesPerStep));
    }

    // Slot de sample joué par un pas : son verrou de sample, sinon le slot de la part.
    inline int sampleSlot (const model::Step& step, const model::TrackSound& sound) noexcept
    {
        const auto* lock = step.findLock (model::ParamId::SampleLock);
        const int locked = lock != nullptr ? static_cast<int> (lock->value + 0.5f) : 0;
        return locked > 0 ? locked - 1 : sound.sampleSlot;
    }

    // kMidiBaseNote + Pitch arrondi au demi-ton, borné à 0..127.
    inline int midiNote (const model::Step& step, const model::TrackSound& sound) noexcept
    {
        const auto pitch = std::lround (lockedOrBase (step, sound, model::ParamId::Pitch));
        return static_cast<int> (std::clamp<long> (kMidiBaseNote + pitch, 0, 127));
    }

    // Volume x 127, arrondi, borné à 1..127 (une vélocité 0 vaudrait un note off).
    inline int midiVelocity (const model::Step& step, const model::TrackSound& sound) noexcept
    {
        const auto velocity = std::lround (lockedOrBase (step, sound, model::ParamId::Volume) * 127.0f);
        return static_cast<int> (std::clamp<long> (velocity, 1, 127));
    }
}
