#include <decatrack/core/midi/MidiSettings.h>
#include <decatrack/core/seq/TrigParams.h>

#include <algorithm>
#include <cmath>

namespace decatrack::midi
{
    namespace
    {
        using model::ParamId;

        // Degres de chaque gamme, un bit par demi-ton a partir de la tonique.
        constexpr unsigned bits (std::initializer_list<int> degrees) noexcept
        {
            unsigned m = 0;

            for (const int d : degrees)
                m |= 1u << d;

            return m;
        }

        constexpr unsigned kScales[model::kNumArpScales] = {
            0xFFFu,
            bits ({ 0, 2, 4, 5, 7, 9, 11 }),
            bits ({ 0, 2, 3, 5, 7, 8, 10 }),
            bits ({ 0, 2, 3, 5, 7, 9, 10 }),
            bits ({ 0, 1, 3, 5, 7, 8, 10 }),
            bits ({ 0, 2, 4, 6, 7, 9, 11 }),
            bits ({ 0, 2, 4, 5, 7, 9, 10 }),
            bits ({ 0, 2, 3, 5, 7, 8, 11 }),
            bits ({ 0, 2, 4, 7, 9 }),
            bits ({ 0, 3, 5, 7, 10 }),
            bits ({ 0, 3, 5, 6, 7, 10 }),
            bits ({ 0, 2, 4, 6, 8, 10 }),
        };

        constexpr const char* kScaleNames[model::kNumArpScales] = {
            "OFF", "MAJ", "MIN", "DOR", "PHRY", "LYD", "MIXO", "HMIN", "MPEN", "mPEN", "BLUE", "WHOL" };

        constexpr const char* kModeNames[model::kNumArpModes] = { "OFF", "TRUE", "UP", "DOWN", "CYCL", "SHFL", "RAND" };

        int toInt (float v) noexcept { return static_cast<int> (std::lround (v)); }
    }

    int snapToScale (int note, int scale, int root) noexcept
    {
        note = std::clamp (note, 0, 127);

        if (scale <= 0 || scale >= model::kNumArpScales)
            return note;

        for (int n = note; n >= 0; --n)
            if ((kScales[scale] >> (((n - root) % 12 + 12) % 12) & 1u) != 0)
                return n;

        return note;
    }

    int snapSemitones (int semitones, int scale, int root) noexcept
    {
        if (scale <= 0 || scale >= model::kNumArpScales)
            return semitones;

        return snapToScale (seq::kMidiBaseNote + semitones, scale, root) - seq::kMidiBaseNote;
    }

    int foldedSemitones (int key, int scale, int root) noexcept
    {
        if (scale <= 0 || scale >= model::kNumArpScales || key < 0)
            return key;

        std::array<int, 12> degrees {};
        int count = 0;

        for (int d = 0; d < 12; ++d)
            if ((kScales[scale] >> d & 1u) != 0)
                degrees[static_cast<std::size_t> (count++)] = d;

        return root + 12 * (key / count) + degrees[static_cast<std::size_t> (key % count)];
    }

    const char* arpScaleName (int scale) noexcept
    {
        return scale >= 0 && scale < model::kNumArpScales ? kScaleNames[scale] : "-";
    }

    const char* arpModeName (int mode) noexcept
    {
        return mode >= 0 && mode < model::kNumArpModes ? kModeNames[mode] : "-";
    }

    MidiSettings midiSettings (const model::TrackSound& sound, const model::Step& step, int trackChannel) noexcept
    {
        const auto get = [&] (ParamId id) { return seq::lockedOrBase (step, sound, id); };
        MidiSettings s;

        const int channel = toInt (sound.param (ParamId::MidiChannel));
        s.channel = channel == 0 ? trackChannel : (channel >= 17 ? 0 : channel);
        s.note = std::clamp (toInt (get (ParamId::MidiNote)), 0, 127);
        s.velocity = std::clamp (toInt (get (ParamId::MidiVel)), 0, 127);
        const float len = get (ParamId::MidiLen);
        s.infinite = len >= static_cast<float> (model::kMidiLenInfinite);
        s.lenSteps = len;

        for (int i = 0; i < 3; ++i)
            s.offsets[static_cast<std::size_t> (i)] = toInt (get (static_cast<ParamId> (static_cast<int> (ParamId::MidiNote2) + i)));

        s.transpose = toInt (get (ParamId::ArpTranspose));
        s.legato = get (ParamId::ArpLegato) >= 0.5f;
        s.mode = static_cast<model::ArpModeType> (std::clamp (toInt (get (ParamId::ArpMode)), 0, model::kNumArpModes - 1));
        s.speed = std::clamp (toInt (get (ParamId::ArpSpeed)), 1, 48);
        s.range = std::clamp (toInt (get (ParamId::ArpRange)), 1, 4);
        s.noteLen = std::clamp (toInt (get (ParamId::ArpNoteLen)), 1, 48);
        s.arpLength = std::clamp (toInt (sound.param (ParamId::ArpLength)), 1, model::kNumArpSteps);
        s.mask = static_cast<unsigned> (std::clamp (toInt (sound.param (ParamId::ArpMask)), 0, 65535));
        s.scale = std::clamp (toInt (sound.param (ParamId::ArpScale)), 0, model::kNumArpScales - 1);
        s.root = std::clamp (toInt (sound.param (ParamId::ArpRoot)), 0, 11);

        for (int i = 0; i < model::kNumArpSteps; ++i)
            s.stepOffsets[static_cast<std::size_t> (i)] = toInt (sound.param (model::arpStepParam (i)));

        for (int i = 0; i < model::kNumMidiCtrls; ++i)
            s.ctrl[static_cast<std::size_t> (i)] = std::clamp (toInt (get (model::midiCtrlParam (i))), -1, 127);

        for (int i = 0; i < model::kNumMidiCcs; ++i)
            s.ccNumbers[static_cast<std::size_t> (i)] = std::clamp (toInt (sound.param (model::midiCcNumParam (i))), 0, 127);

        return s;
    }
}
