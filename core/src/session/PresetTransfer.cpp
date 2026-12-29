#include <decatrack/core/session/PresetTransfer.h>

#include <decatrack/core/model/OctaMode.h>
#include <decatrack/core/session/BankEditing.h>
#include <decatrack/core/session/OctaCompliance.h>
#include <decatrack/core/session/SlotEditing.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <system_error>

namespace decatrack::session
{
    namespace
    {
        namespace fs = std::filesystem;

        bool validRef (PatternRef ref) noexcept
        {
            return model::isValidBank (ref.bank) && model::isValidPatternIndex (ref.pattern);
        }

        // Le son d'une piste et son sample, sortis du projet.
        void takeSound (const model::Project& project, const model::TrackSound& from, model::TrackSound& sound,
                        model::PresetSample& sample)
        {
            sound = from;
            sample = {};

            if (! model::usesSampleFile (sound.machine))
            {
                sound.sampleSlot = -1;
                return;
            }

            if (! model::isValidFlexSlot (sound.sampleSlot))
                return; // -1, ou un recorder

            const bool streamed = sound.machine == model::MachineType::Static;
            sample.file = slotFile (project, streamed, sound.sampleSlot);

            if (! sample.file.empty())
                sample.setup = project.sampleSetup (sound.machine, sound.sampleSlot);

            sound.sampleSlot = -1;
        }

        // Slot du son dans le projet, chargé au besoin ; -1 : aucun libre.
        int slotFor (model::Project& project, model::MachineType machine, const model::PresetSample& sample)
        {
            const bool streamed = machine == model::MachineType::Static;

            for (int slot = 0; slot < kNumFlexSlots; ++slot)
                if (! slotFile (project, streamed, slot).empty() && project.sampleSetup (machine, slot) == sample.setup
                    && sameFileContent (slotFile (project, streamed, slot), sample.file))
                    return slot;

            for (int slot = 0; slot < kNumFlexSlots; ++slot)
                if (slotFile (project, streamed, slot).empty() && ! sampleSlotReferenced (project, streamed, slot))
                {
                    setSlotFile (project, streamed, slot, sample.file);
                    project.setSampleSetup (machine, slot, sample.setup);
                    return slot;
                }

            return -1;
        }

        bool placeSound (model::Project& project, const model::TrackSound& sound, const model::PresetSample& sample,
                         model::TrackSound& out)
        {
            out = sound;

            if (! model::usesSampleFile (sound.machine) || sample.file.empty())
                return true;

            out.sampleSlot = slotFor (project, sound.machine, sample);
            return out.sampleSlot >= 0;
        }

        // Parts jouées par au moins un pattern écrit (bit = part, par bank).
        std::array<unsigned, model::kNumBanks> writtenParts (const model::Project& project)
        {
            std::array<unsigned, model::kNumBanks> used {};

            for (int b = 0; b < model::kNumBanks; ++b)
                for (int p = 0; p < model::kPatternsPerBank; ++p)
                    if (patternHasTrigs (project, model::patternId (b, p)))
                        used[static_cast<std::size_t> (b)] |= 1u << project.pattern (b, p).partIndex;

            return used;
        }

        // Un preset de la réserve comparé à une piste : réglages d'abord, fichiers ensuite.
        bool trackSounds (const model::Project& project, const model::TrackSound& track, const model::Preset& preset)
        {
            if (track.machine != preset.sound.machine || track.params != preset.sound.params)
                return false;

            model::Preset other;
            takeSound (project, track, other.sound, other.sample);
            return sameSound (other, preset);
        }
    }

    model::Preset presetFromTrack (const model::Project& project, PatternRef ref, int track)
    {
        model::Preset preset;

        if (! validRef (ref) || ! model::isValidTrack (track))
            return preset;

        takeSound (project, project.partForPattern (ref.bank, ref.pattern).track (track), preset.sound, preset.sample);

        if (model::isMidiMachine (preset.sound.machine))
            preset.tags = model::kMidiPresetTag;

        return preset;
    }

    model::Kit kitFromPart (const model::Project& project, int bank, int part)
    {
        model::Kit kit;

        if (! model::isValidBank (bank) || ! model::isValidPartIndex (part))
            return kit;

        kit.part = project.part (bank, part);

        for (int t = 0; t < kNumTracks; ++t)
            takeSound (project, project.part (bank, part).track (t), kit.part.track (t),
                       kit.samples[static_cast<std::size_t> (t)]);

        return kit;
    }

    std::string suggestedPresetName (const model::Project& project, PatternRef ref, int track)
    {
        const auto preset = presetFromTrack (project, ref, track);
        std::string name;

        if (! preset.sample.file.empty())
            name = utf8FromPath (pathFromUtf8 (preset.sample.file).stem());
        else
        {
            constexpr const char* kMachines[] = { "FLEX", "STATIC", "THRU", "NEIGHBOR", "PICKUP", "MIDI" };
            name = "T" + std::to_string (track + 1) + " " + kMachines[static_cast<int> (preset.sound.machine)];
        }

        for (auto& c : name)
            if (static_cast<unsigned char> (c) < 128)
                c = static_cast<char> (std::toupper (static_cast<unsigned char> (c)));

        if (name.size() > static_cast<std::size_t> (model::kMaxPresetNameLength))
        {
            auto length = static_cast<std::size_t> (model::kMaxPresetNameLength);

            while (length > 0 && (static_cast<unsigned char> (name[length]) & 0xc0) == 0x80) // jamais au milieu d'un caractère
                --length;

            name.resize (length);
        }

        return name;
    }

    bool applyPreset (model::Project& project, PatternRef ref, int track, const model::Preset& preset)
    {
        if (! validRef (ref) || ! model::isValidTrack (track)
            || ! project.allowsMachine (track, preset.sound.machine))
            return false;

        model::TrackSound sound;
        const bool placed = placeSound (project, preset.sound, preset.sample, sound);
        const int part = project.pattern (ref.bank, ref.pattern).partIndex;

        if (sound != project.part (ref.bank, part).track (track))
            project.editPart (ref.bank, part).track (track) = sound;

        return placed;
    }

    model::Part kitContent (const model::Project& project, const model::Kit& kit)
    {
        auto content = kit.part;

        // Un sample sans slot encore : la piste n'est pas vierge.
        for (int t = 0; t < kNumTracks; ++t)
            if (! kit.samples[static_cast<std::size_t> (t)].file.empty())
                content.track (t).sampleSlot = 0;

        return model::conformBlankTracks (std::move (content), project.octatrack);
    }

    bool applyKit (model::Project& project, int bank, int part, const model::Kit& kit)
    {
        if (! model::isValidBank (bank) || ! model::isValidPartIndex (part)
            || blockedTrack (project, bank, part, kitContent (project, kit)) >= 0)
            return false;

        auto loaded = model::conformBlankTracks (kit.part, project.octatrack);
        const auto content = kitContent (project, kit);
        bool placed = true;

        for (int t = 0; t < kNumTracks; ++t)
        {
            auto sound = content.track (t);
            sound.sampleSlot = kit.part.track (t).sampleSlot;
            placed = placeSound (project, sound, kit.samples[static_cast<std::size_t> (t)], loaded.track (t)) && placed;
        }

        if (loaded != project.part (bank, part))
            project.editPart (bank, part) = loaded;

        return placed;
    }

    int loadKitToEmptyPatterns (model::Project& project, const model::Kit& kit)
    {
        const auto written = writtenParts (project);
        const auto blank = *model::layoutDefaultPart (project.octatrack);
        model::Part loaded;
        bool prepared = false;
        int count = 0;

        for (int b = 0; b < model::kNumBanks; ++b)
        {
            unsigned empty = 0; // parts jouées par les patterns vides de la bank

            for (int p = 0; p < model::kPatternsPerBank; ++p)
                if (! patternHasTrigs (project, model::patternId (b, p)))
                    empty |= 1u << project.pattern (b, p).partIndex;

            for (int part = 0; part < model::kPartsPerBank; ++part)
            {
                if ((empty >> part & 1u) == 0 || (written[static_cast<std::size_t> (b)] >> part & 1u) != 0
                    || project.part (b, part) != blank)
                    continue;

                if (! prepared)
                {
                    applyKit (project, b, part, kit); // place les samples une seule fois
                    loaded = project.part (b, part);
                    prepared = true;
                }
                else
                    project.editPart (b, part) = loaded;

                if (loaded == blank)
                    return 0; // kit vide

                ++count;
            }
        }

        return count;
    }

    PoolResult addToPool (model::Project& project, const model::Preset& preset)
    {
        if (model::isMidiMachine (preset.sound.machine))
            return PoolResult::MidiRefused;

        for (const auto& entry : *project.pool)
            if (entry.name == preset.name && sameSound (entry, preset))
                return PoolResult::AlreadyThere;

        if (project.pool->size() >= static_cast<std::size_t> (model::kMaxPoolPresets))
            return PoolResult::Full;

        auto entry = preset;
        entry.locked = false;
        project.pool.edit().push_back (std::move (entry));
        return PoolResult::Added;
    }

    int addKitToPool (model::Project& project, const model::Kit& kit)
    {
        const model::TrackSound blank;
        int added = 0;

        for (int t = 0; t < kNumTracks; ++t)
        {
            model::Preset preset;
            preset.sound = kit.part.track (t);
            preset.sample = kit.samples[static_cast<std::size_t> (t)];

            if (preset.sound == blank && preset.sample.file.empty())
                continue;

            preset.name = kit.name.substr (0, static_cast<std::size_t> (model::kMaxPresetNameLength - 4)) + " T"
                          + std::to_string (t + 1);
            added += addToPool (project, preset) == PoolResult::Added ? 1 : 0;
        }

        return added;
    }

    bool sameFileContent (const std::string& a, const std::string& b)
    {
        if (a == b)
            return true;

        if (a.empty() || b.empty())
            return false;

        const auto first = pathFromUtf8 (a), second = pathFromUtf8 (b);
        std::error_code error;
        const auto size = fs::file_size (first, error);

        if (error || fs::file_size (second, error) != size || error)
            return false;

        std::ifstream x (first, std::ios::binary), y (second, std::ios::binary);
        std::vector<char> left (65536), right (65536);

        while (x && y)
        {
            x.read (left.data(), static_cast<std::streamsize> (left.size()));
            y.read (right.data(), static_cast<std::streamsize> (right.size()));

            if (x.gcount() != y.gcount() || ! std::equal (left.begin(), left.begin() + x.gcount(), right.begin()))
                return false;
        }

        return x.eof() && y.eof();
    }

    bool sameSound (const model::Preset& a, const model::Preset& b)
    {
        return a.sound == b.sound && a.sample.setup == b.sample.setup && sameFileContent (a.sample.file, b.sample.file);
    }

    bool presetUsed (const model::Project& project, const model::Preset& preset)
    {
        const auto written = writtenParts (project);

        for (int b = 0; b < model::kNumBanks; ++b)
            for (int part = 0; part < model::kPartsPerBank; ++part)
                if ((written[static_cast<std::size_t> (b)] >> part & 1u) != 0)
                    for (int t = 0; t < kNumTracks; ++t)
                        if (trackSounds (project, project.part (b, part).track (t), preset))
                            return true;

        return false;
    }

    bool kitUsed (const model::Project& project, const model::Kit& kit)
    {
        const auto written = writtenParts (project);
        const auto content = kitContent (project, kit); // en mode Octatrack, les pistes vierges suivent le mode

        for (int b = 0; b < model::kNumBanks; ++b)
            for (int part = 0; part < model::kPartsPerBank; ++part)
            {
                const auto& candidate = project.part (b, part);

                if ((written[static_cast<std::size_t> (b)] >> part & 1u) == 0 || candidate.scenes != kit.part.scenes
                    || candidate.sideScene != kit.part.sideScene)
                    continue;

                bool same = true;

                for (int t = 0; same && t < kNumTracks; ++t)
                {
                    model::Preset preset;
                    preset.sound = content.track (t);
                    preset.sound.sampleSlot = kit.part.track (t).sampleSlot;
                    preset.sample = kit.samples[static_cast<std::size_t> (t)];
                    same = trackSounds (project, candidate.track (t), preset);
                }

                if (same)
                    return true;
            }

        return false;
    }
}
