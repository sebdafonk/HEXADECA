#pragma once

#include "Lfo.h"

#include <array>
#include <cstdint>

namespace decatrack::mod
{
    // Réglages des LFO d'une piste : les kNumLfos LFO et la forme dessinée qu'ils partagent.
    struct TrackLfoParams
    {
        std::array<LfoSettings, model::kNumLfos> lfos {};
        LfoDesign design = defaultDesign();
        bool midi = false; // piste en machine MIDI : destinations MIDI (PB, AT, CC1..10, VEL), etendue 64

        static constexpr LfoDesign defaultDesign() noexcept
        {
            LfoDesign d {};

            for (int s = 0; s < model::kLfoDesignSteps; ++s)
                d[static_cast<std::size_t> (s)] = model::paramInfo (model::lfoDesignParam (s)).defaultValue;

            return d;
        }

        bool operator== (const TrackLfoParams&) const = default;
    };

    // Décalage de chaque destination (indexé par LfoDest ; Off reste à 0) : somme, sur les LFO qui
    // la visent, de profondeur x forme x lfoDestSpan.
    using LfoOffsets = std::array<double, kNumLfoDests>;

    inline double offset (const LfoOffsets& offsets, LfoDest dest) noexcept
    {
        return offsets[static_cast<std::size_t> (dest)];
    }

    // Les LFO d'une piste (module 2.5). Réglés à chaque trig Sample qui démarre une note (part +
    // p-locks, puis trigger : redémarrage selon le mode de chaque LFO), changés par les p-locks de
    // LFO d'un trig Lock (sans redémarrage). Entre deux notes, ils gardent les réglages de la dernière.
    //
    // Thread audio : tout est noexcept, sans allocation.
    class TrackLfos
    {
    public:
        // track : graine des tirages RND (différente pour chaque LFO de chaque piste).
        void reset (int track) noexcept;
        void set (const TrackLfoParams& params, const LfoTime& now) noexcept;
        void trigger (const LfoTime& now, std::uint64_t trigKey) noexcept;
        void retime (const LfoTime& now) noexcept;

        // Au moins un LFO avec une destination et une profondeur non nulle.
        bool isActive() const noexcept { return active; }

        LfoOffsets offsets (const LfoTime& t) const noexcept;

        const TrackLfoParams& params() const noexcept { return current; }
        const Lfo& lfo (int index) const noexcept { return lfos[static_cast<std::size_t> (index)]; }

    private:
        TrackLfoParams current;
        std::array<Lfo, model::kNumLfos> lfos {};
        bool active = false;
    };
}
