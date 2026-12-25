#include <decatrack/core/midi/MidiSettings.h>
#include <decatrack/core/render/SamplerProcessor.h>
#include <decatrack/core/seq/TrigParams.h>

// Clavier MIDI : une note joue comme un pad CHROM, SLICE ou SLOT, par-dessus le séquenceur (contrairement
// au MIDI IN d'une piste, qui remplace ses trigs Sample : SamplerMidiIn.cpp).
namespace decatrack::render
{
    namespace
    {
        constexpr int kRootNote = seq::kMidiBaseNote; // CHROM : hauteur de la part
        constexpr int kFirstNote = 36;                // SLICE : slice 1 ; SLOT : slot 1
    }

    // Un seul mot : canal (5 bits), piste (4), pads (2), slot (8), canal AUTO (5).
    void SamplerProcessor::setKeyboard (const KeyboardSetup& setup) noexcept
    {
        static_assert (kNumTracks <= 16);
        keyboard.store (static_cast<std::uint32_t> (setup.channel & 31)
                            | static_cast<std::uint32_t> (setup.track & 15) << 5
                            | static_cast<std::uint32_t> (setup.action) << 9
                            | static_cast<std::uint32_t> (setup.slot & 255) << 11
                            | static_cast<std::uint32_t> (setup.autoChannel & 31) << 19,
                        std::memory_order_relaxed);
    }

    KeyboardSetup SamplerProcessor::keyboardSetup() const noexcept
    {
        const auto packed = keyboard.load (std::memory_order_relaxed);
        KeyboardSetup setup;
        setup.channel = static_cast<int> (packed & 31u);
        setup.track = static_cast<int> (packed >> 5 & 15u);
        setup.action = static_cast<KeyboardAction> (packed >> 9 & 3u);
        setup.slot = static_cast<int> (packed >> 11 & 255u);
        setup.autoChannel = static_cast<int> (packed >> 19 & 31u);
        return setup;
    }

    void SamplerProcessor::playKeyboardNote (int track, int note, int velocity, int offset, const KeyboardSetup& setup) noexcept
    {
        if (track < 0 || track >= kNumTracks)
            return;

        const auto& pattern = seq::patternOfId (*project, livePattern);
        const auto& sound = project->part (model::bankOfId (livePattern), pattern.partIndex).track (track);

        PlayRequest request;
        request.track = track;
        request.slot = track == setup.track ? setup.slot : 0;
        request.on = true;
        int value = 0;

        if (setup.action == KeyboardAction::Chrom)
        {
            // Gamme de la piste (SCAL / ROOT) : une touche hors gamme descend sur la note de gamme.
            value = request.semitones = midi::snapSemitones (note - kRootNote,
                                                             static_cast<int> (sound.param (model::ParamId::ArpScale) + 0.5f),
                                                             static_cast<int> (sound.param (model::ParamId::ArpRoot) + 0.5f));
        }
        else if (setup.action == KeyboardAction::Slice)
        {
            const auto& sample = project->sampleSetup (sound.machine, request.slot > 0 ? request.slot - 1 : sound.sampleSlot);
            value = request.slice = note - kFirstNote + 1;

            if (! sample.hasSlices() || value < 1 || value > sample.slices)
                return;
        }
        else
        {
            value = note - kFirstNote;
            const bool valid = sound.machine == model::MachineType::Static ? model::isValidStaticSlot (value)
                                                                           : model::isValidFlexSlot (value);

            if (! valid)
                return;

            request.slot = value + 1;
        }

        const int key = heldNoteKey (setup.channel == KeyboardSetup::kTrackChannels ? project->trackMidiChannel (track)
                                                                                    : setup.channel,
                                     note);
        bool recorded = false;

        if (! model::isLiveMachine (sound.machine) && ! project->isMaster (track))
        {
            const auto param = setup.action == KeyboardAction::Chrom   ? model::ParamId::Pitch
                               : setup.action == KeyboardAction::Slice ? model::ParamId::Slice
                                                                       : model::ParamId::SampleLock;
            recorded = recordNote (track, key, param, static_cast<float> (value), true, velocity, offset);
        }

        if (! startPlayed (request, samplesPerQuarter, offset, velocity)) // machine sans sample, slot vide
            return;

        keyHeld[static_cast<std::size_t> (track)] = key;
        deferred[static_cast<std::size_t> (track)].key = deferred[static_cast<std::size_t> (track)].active ? key : -1;

        if (! recorded) // enregistrée : pas de verrou sur le pas sélectionné en plus
            keyboardNotes.tryPush ({ track, setup.action, value }); // interface fermée : la file pleine est ignorée
    }

    // Comme un pad relâché : la note reprend sa durée de Gate.
    void SamplerProcessor::releaseKeyboardNotes (int channel, int note, bool all) noexcept
    {
        for (int t = 0; t < kNumTracks; ++t)
        {
            auto& held = keyHeld[static_cast<std::size_t> (t)];

            if (held < 0 || held / 128 != channel - 1 || ! (all || held % 128 == note))
                continue;

            const auto key = std::uint32_t { 1 } << t;

            releaseDeferred (t);

            if ((heldKeys & key) != 0)
                voices[static_cast<std::size_t> (t)].setGate (heldGate[static_cast<std::size_t> (t)]);

            heldKeys &= ~key;
            held = -1;
        }
    }
}
