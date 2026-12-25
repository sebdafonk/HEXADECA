#include <decatrack/core/render/SamplerProcessor.h>

#include <algorithm>
#include <cmath>

// Machine MIDI : la piste n'a pas de voix. Chaque trig Sample envoie un accord ou lance l'arpegiateur
// (midi::MidiMachine) ; les controles (pitch bend, aftertouch, CC) suivent la part, les p-locks et
// les LFO ; bank et programme partent quand la part change.
namespace decatrack::render
{
    namespace
    {
        constexpr std::uint32_t bit (int track) noexcept { return std::uint32_t { 1 } << track; }

        std::array<double, model::kNumMidiCtrls> controlOffsets (const mod::LfoOffsets& offsets) noexcept
        {
            std::array<double, model::kNumMidiCtrls> mod {};

            for (int i = 0; i < model::kNumMidiCtrls; ++i)
                mod[static_cast<std::size_t> (i)] = offsets[static_cast<std::size_t> (1 + i)];

            return mod;
        }
    }

    void SamplerProcessor::prepareMidiMachine() noexcept
    {
        midiMachine.reset();
        midiMask = seqNoteOn = 0;
    }

    void SamplerProcessor::triggerMidi (const seq::TrigEvent& event) noexcept
    {
        const auto track = static_cast<std::size_t> (event.track);
        const std::int64_t now = blockClock + event.offset;
        midiMask |= bit (event.track);
        midiMachine.runUntil (now, midi);

        midiMachine.observePart (event.track, midi::midiSettings (*event.sound, noLocks, event.midiChannel));
        const auto settings = midi::midiSettings (*event.sound, *event.step, event.midiChannel);

        auto& trackLfos = lfos[track];
        const auto time = lfoTime (now);
        trackLfos.set (lfoParams (*event.sound, *event.step), time);
        trackLfos.trigger (time, static_cast<std::uint64_t> (event.tick));

        int velocity = settings.velocity;
        std::array<double, model::kNumMidiCtrls> mod {};

        if (trackLfos.isActive())
        {
            const auto offsets = trackLfos.offsets (time);
            mod = controlOffsets (offsets);
            velocity = std::clamp (static_cast<int> (std::lround (velocity + offsets[static_cast<std::size_t> (mod::kMidiLfoVelocityDest)])), 0, 127);
        }

        midiMachine.modulate (event.track, mod);
        midiMachine.trig (event.track, now, event.samplesPerStep, settings, velocity, midi);
        modulated[track] = trackLfos.isActive();
    }

    // Trig Lock ou trigless : seuls les controles verrouillés partent.
    void SamplerProcessor::lockMidi (const seq::TrigEvent& event) noexcept
    {
        const std::int64_t now = blockClock + event.offset;
        midiMask |= bit (event.track);
        midiMachine.runUntil (now, midi);
        midiMachine.setControls (event.track, midi::midiSettings (*event.sound, *event.step, event.midiChannel));
        midiMachine.sendControls (event.track, now, midi);
    }

    // Réglages de la part (modifiés à la main) et LFO : une fois par intervalle de contrôle.
    void SamplerProcessor::updateMidiControls (std::int64_t sample) noexcept
    {
        const auto& pattern = seq::patternOfId (*project, livePattern);
        const auto& part = project->part (model::bankOfId (livePattern), pattern.partIndex);
        const auto time = lfoTime (sample);
        midiMachine.runUntil (sample, midi);

        for (int t = 0; t < kNumTracks; ++t)
        {
            if ((midiMask & bit (t)) == 0)
                continue;

            const auto& trackLfos = lfos[static_cast<std::size_t> (t)];
            midiMachine.observePart (t, midi::midiSettings (part.track (t), noLocks, project->trackMidiChannel (t)));
            midiMachine.modulate (t, controlOffsets (trackLfos.isActive() ? trackLfos.offsets (time) : mod::LfoOffsets {}));
            midiMachine.sendControls (t, sample, midi);
            modulated[static_cast<std::size_t> (t)] = trackLfos.isActive();
        }
    }

    // Pistes en machine MIDI du pattern en cours ; bank et programme au changement de part.
    void SamplerProcessor::configureMidi (const model::Part& part, int bank, int partIndex, std::int64_t sample) noexcept
    {
        const auto before = midiMask;
        midiMask = 0;

        for (int t = 0; t < kNumTracks; ++t)
        {
            const bool isMidi = ! project->isMaster (t) && model::isMidiMachine (part.track (t).machine);

            if (! isMidi)
            {
                if ((before & bit (t)) != 0)
                {
                    midiMachine.runUntil (sample, midi);
                    midiMachine.stopTrack (t, sample, midi);
                }

                continue;
            }

            midiMask |= bit (t);
            const auto s = midi::midiSettings (part.track (t), noLocks, project->trackMidiChannel (t));
            const auto& sound = part.track (t);
            midiMachine.setup (t, sample, bank * model::kPartsPerBank + partIndex, s.channel,
                               static_cast<int> (std::lround (sound.param (model::ParamId::MidiBank))),
                               static_cast<int> (std::lround (sound.param (model::ParamId::MidiSubBank))),
                               static_cast<int> (std::lround (sound.param (model::ParamId::MidiProgram))), midi);
        }
    }

    // Arrêt du transport : fin des notes et arpèges, puis les valeurs repartiront au prochain départ.
    void SamplerProcessor::stopMidiMachine() noexcept
    {
        midiMachine.stopAll (blockClock, midi);
        midiMachine.resetSent();
        seqNoteOn = 0;
    }
}
