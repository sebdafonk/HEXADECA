#include <decatrack/core/mod/TrackLfos.h>

namespace decatrack::mod
{
    void TrackLfos::reset (int track) noexcept
    {
        current = {};
        active = false;

        for (int i = 0; i < model::kNumLfos; ++i)
            lfos[static_cast<std::size_t> (i)].reset (static_cast<std::uint64_t> (track * model::kNumLfos + i + 1));
    }

    void TrackLfos::set (const TrackLfoParams& params, const LfoTime& now) noexcept
    {
        current = params;
        active = false;

        for (int i = 0; i < model::kNumLfos; ++i)
        {
            const auto& settings = params.lfos[static_cast<std::size_t> (i)];
            lfos[static_cast<std::size_t> (i)].set (settings, now);
            active = active || settings.isActive();
        }
    }

    void TrackLfos::trigger (const LfoTime& now, std::uint64_t trigKey) noexcept
    {
        for (auto& lfo : lfos)
            lfo.trigger (now, trigKey, current.design);
    }

    void TrackLfos::retime (const LfoTime& now) noexcept
    {
        for (auto& lfo : lfos)
            lfo.retime (now);
    }

    LfoOffsets TrackLfos::offsets (const LfoTime& t) const noexcept
    {
        LfoOffsets result {};

        for (const auto& lfo : lfos)
        {
            const auto& s = lfo.settings();

            if (s.isActive())
                result[static_cast<std::size_t> (s.dest)] += s.depth * lfo.value (t, current.design) * (current.midi ? kMidiLfoSpan : lfoDestSpan (s.dest));
        }

        return result;
    }
}
