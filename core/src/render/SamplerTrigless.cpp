#include <decatrack/core/render/SamplerProcessor.h>
#include <decatrack/core/seq/TrigParams.h>

// Trigless trigs et one-shots du moteur (module 2d).
namespace decatrack::render
{
    namespace
    {
        using model::ParamId;

        // Aucun p-lock. Construit au chargement : un vecteur vide alloue en Debug sous MSVC.
        const model::Step kNoTriglessLocks {};

        std::uint64_t oneShotBits (std::uint32_t tracks, bool play, bool record) noexcept
        {
            const std::uint64_t mask = tracks & ((std::uint32_t { 1 } << kNumTracks) - 1u);
            return (play ? mask : 0u) | (record ? mask << 32 : 0u);
        }
    }

    // Comme un trig Lock (p-locks sur la note en cours), et les LFO et l'enveloppe du filtre repartent,
    // qu'une note joue ou non. L'enveloppe d'amplitude et le sample ne sont pas relancés.
    void SamplerProcessor::applyTriglessTrig (const seq::TrigEvent& event) noexcept
    {
        const auto t = static_cast<std::size_t> (event.track);
        const auto& step = *event.step;
        const auto now = lfoTime (blockClock + event.offset);

        if (model::isLiveMachine (event.sound->machine))
        {
            lockLive (event); // réglages de la piste, p-locks du pas compris
            effects[t].set (effects[t].params(), true);
        }
        else
        {
            auto& trackVoice = voices[t];

            if (const auto* lock = step.findLock (ParamId::Freeze))
                effects[t].lockFreeze (lock->value >= 0.5f);

            if (const auto* playing = trackVoice.playingVoice())
                if (const auto live = lockTrigParams (playing->liveParams(), step))
                    trackVoice.applyLive (*live);

            // Réglages en vigueur ; ceux de la part quand la piste n'a encore joué aucune note.
            const bool noted = scenes[t].hasNote;
            auto effect = noted ? effects[t].params() : fxParams (*event.sound, kNoTriglessLocks);
            auto lfo = noted ? lfos[t].params() : lfoParams (*event.sound, kNoTriglessLocks);

            if (const auto locked = lockTrigFxParams (effect, step))
                effect = *locked;

            // Attack et Decay du filtre : l'enveloppe repart, leurs p-locks comptent donc.
            if (const auto* lock = step.findLock (ParamId::FilterAttack))
                effect.filter.envAttackMs = lock->value;

            if (const auto* lock = step.findLock (ParamId::FilterDecay))
                effect.filter.envDecayMs = lock->value;

            effects[t].set (effect, true);

            if (const auto locked = lockTrigLfoParams (lfo, step))
                lfo = *locked;

            lfos[t].set (lfo, now);
            lockScenes (event);
        }

        lfos[t].trigger (now, static_cast<std::uint64_t> (event.tick));

        if (lfos[t].isActive() || modulated[t])
            applyModulation (event.track, lfos[t].offsets (now), 0);
    }

    // ---- One-shots ------------------------------------------------------------------------------------

    void SamplerProcessor::armOneShots (std::uint32_t tracks, bool play, bool record) noexcept
    {
        const auto bits = oneShotBits (tracks, play, record);
        oneShotDisarm.fetch_and (~bits, std::memory_order_relaxed);
        oneShotArm.fetch_or (bits, std::memory_order_relaxed);
    }

    void SamplerProcessor::disarmOneShots (std::uint32_t tracks, bool play, bool record) noexcept
    {
        const auto bits = oneShotBits (tracks, play, record);
        oneShotArm.fetch_and (~bits, std::memory_order_relaxed);
        oneShotDisarm.fetch_or (bits, std::memory_order_relaxed);
    }

    std::uint32_t SamplerProcessor::spentOneShots() const noexcept
    {
        const auto spent = (oneShotSpent.load (std::memory_order_relaxed) & ~oneShotArm.load (std::memory_order_relaxed))
                           | oneShotDisarm.load (std::memory_order_relaxed);
        return static_cast<std::uint32_t> (spent);
    }

    std::uint32_t SamplerProcessor::spentRecordOneShots() const noexcept
    {
        const auto spent = (oneShotSpent.load (std::memory_order_relaxed) & ~oneShotArm.load (std::memory_order_relaxed))
                           | oneShotDisarm.load (std::memory_order_relaxed);
        return static_cast<std::uint32_t> (spent >> 32);
    }

    void SamplerProcessor::prepareOneShots() noexcept
    {
        oneShotArm.store (0, std::memory_order_relaxed);
        oneShotDisarm.store (0, std::memory_order_relaxed);
        oneShotSpent.store (0, std::memory_order_relaxed);
    }

    void SamplerProcessor::takeOneShotCommands() noexcept
    {
        const auto arm = oneShotArm.exchange (0, std::memory_order_relaxed);
        const auto disarm = oneShotDisarm.exchange (0, std::memory_order_relaxed);
        sequencer.armOneShots (static_cast<std::uint32_t> (arm));
        sequencer.armRecordOneShots (static_cast<std::uint32_t> (arm >> 32));
        sequencer.disarmOneShots (static_cast<std::uint32_t> (disarm));
        sequencer.disarmRecordOneShots (static_cast<std::uint32_t> (disarm >> 32));
    }

    void SamplerProcessor::publishOneShots() noexcept
    {
        oneShotSpent.store (sequencer.spentOneShots()
                                | static_cast<std::uint64_t> (sequencer.spentRecordOneShots()) << 32,
                            std::memory_order_relaxed);
    }
}
