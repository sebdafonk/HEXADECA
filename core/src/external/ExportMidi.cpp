#include "ExportContext.h"
#include "ExportValues.h"

#include <decatrack/core/seq/TrigParams.h>

#include <algorithm>
#include <cmath>

// Réglages NOTE, ARP, CTRL 1 et CTRL 2 d'une piste MIDI, dans les mêmes 32 octets que les verrous :
// NOTE (6), LFO (6), ARP (6), CTRL 1 (6), CTRL 2 (6), puis les réglages en marche (part seulement).
// Les LFO MIDI ne sont pas écrits (leur destination n'a pas été trouvée dans les fichiers).
namespace decatrack::external
{
    int encodeMidi (const model::TrackSound& sound, const model::Step* step, LockBlock& block)
    {
        using model::ParamId;
        int written = 0;

        const auto put = [&] (std::size_t at, ParamId id, auto&& convert)
        {
            if (step != nullptr && step->findLock (id) == nullptr)
                return;

            const float value = step != nullptr ? seq::lockedOrBase (*step, sound, id) : sound.param (id);
            block[at] = convert (value);
            written += step != nullptr ? 1 : 0;
        };

        const auto plain = [] (float v) { return byteOf (v); };
        const auto offset = [] (float v) { return byteOf (64.0 + v); };
        const auto minusOne = [] (float v) { return byteOf (v - 1.0); };

        put (0, ParamId::MidiNote, plain);
        put (1, ParamId::MidiVel, plain);
        // LEN : 6 par pas, 127 = sans fin.
        put (2, ParamId::MidiLen, [] (float v)
        {
            return v >= static_cast<float> (model::kMidiLenInfinite) ? std::uint8_t { 127 } : byteOf (v * 6.0f, 1, 126);
        });
        put (3, ParamId::MidiNote2, offset);
        put (4, ParamId::MidiNote3, offset);
        put (5, ParamId::MidiNote4, offset);

        put (12, ParamId::ArpTranspose, offset);
        put (13, ParamId::ArpLegato, plain);
        put (14, ParamId::ArpMode, plain);
        put (15, ParamId::ArpSpeed, minusOne); // 5 à l'écran : « 6 » = double-croche
        put (16, ParamId::ArpRange, minusOne);
        put (17, ParamId::ArpNoteLen, plain);

        // PB, AT, CC1..CC10 : un réglage éteint (-1) garde sa valeur d'origine, éteinte.
        unsigned enabled = 0;

        for (int i = 0; i < model::kNumMidiCtrls; ++i)
        {
            const auto id = model::midiCtrlParam (i);
            const std::size_t at = static_cast<std::size_t> (18 + i);

            if (step != nullptr)
            {
                const auto* lock = step->findLock (id);

                if (lock != nullptr && lock->value >= 0.0f)
                {
                    block[at] = byteOf (lock->value);
                    ++written;
                }
            }
            else if (sound.param (id) >= 0.0f)
            {
                block[at] = byteOf (sound.param (id));
                enabled |= 1u << i;
            }
        }

        if (step == nullptr)
        {
            block[30] = static_cast<std::uint8_t> (enabled & 0xffu);
            block[31] = static_cast<std::uint8_t> (enabled >> 8);
            return 0;
        }

        // Verrous sans effet sur la machine MIDI (réglages audio) : ils n'en avaient pas non plus ici.
        int midiLocks = 0;

        for (const auto& lock : step->locks)
        {
            const bool midi = lock.param >= ParamId::MidiNote && lock.param < ParamId::Count;
            midiLocks += midi || lock.param == ParamId::RetrigCount ? 1 : 0;
        }

        return midiLocks - written;
    }

    void writeMidiPart (const model::Project& project, const model::Part& part, int m, bool subBank,
                        std::uint8_t* out, SetExportReport& report)
    {
        const int t = model::kOctaAudioTracks + m;
        const auto& sound = part.track (t);
        const auto index = static_cast<std::size_t> (m);

        auto* params = out + kMidiParams + index * kMidiParamsStride;
        LockBlock block {};
        std::copy_n (params, kMidiParamsStride, block.begin());
        encodeMidi (sound, nullptr, block);
        std::copy_n (block.begin(), kMidiParamsStride, params);

        auto* setup = out + kMidiSetups + index * kMidiSetupsStride;
        const auto value = [&] (ParamId id) { return static_cast<int> (std::lround (sound.param (id))); };
        const int chosen = value (ParamId::MidiChannel);
        const int channel = chosen == 0 ? project.trackMidiChannel (t) : (chosen >= 17 ? 0 : chosen);
        setup[0] = static_cast<std::uint8_t> (channel >= 1 ? channel - 1 : 16); // 16 : OFF

        const auto program = [&] (ParamId id) { return static_cast<std::uint8_t> (value (id) < 0 ? 0x80 : value (id)); };
        setup[1] = program (ParamId::MidiBank);
        setup[2] = program (ParamId::MidiProgram);

        if (subBank)
            setup[4] = program (ParamId::MidiSubBank);
        else
            report.leave ("MIDI sub bank (needs OS 1.40)", value (ParamId::MidiSubBank) >= 0 ? 1 : 0);

        setup[14] = static_cast<std::uint8_t> (std::clamp (value (ParamId::ArpLength), 1, model::kNumArpSteps) - 1);

        for (int cc = 0; cc < model::kNumMidiCcs; ++cc)
            setup[20 + cc] = static_cast<std::uint8_t> (std::clamp (value (model::midiCcNumParam (cc)), 0, 127));

        const unsigned mask = static_cast<unsigned> (value (ParamId::ArpMask)) & 0xffffu;
        out[kMidiArpMasks + 2 * index] = static_cast<std::uint8_t> (mask >> 8);
        out[kMidiArpMasks + 2 * index + 1] = static_cast<std::uint8_t> (mask & 0xffu);

        for (int i = 0; i < model::kNumArpSteps; ++i)
            out[kMidiArpOffsets + index * model::kNumArpSteps + static_cast<std::size_t> (i)]
                = static_cast<std::uint8_t> (static_cast<std::int8_t> (value (model::arpStepParam (i))));

        report.leave ("arpeggiator key scale", value (ParamId::ArpScale) != 0 ? 1 : 0);
        report.approximate ("arpeggiator and note lengths: check on the machine", value (ParamId::ArpMode) != 0 ? 1 : 0);

        for (int lfo = 0; lfo < model::kNumLfos; ++lfo)
            report.leave ("MIDI track LFOs",
                          value (model::lfoParam (lfo, model::LfoField::Dest)) != 0
                              && sound.param (model::lfoParam (lfo, model::LfoField::Depth)) != 0.0f ? 1 : 0);
    }
}
