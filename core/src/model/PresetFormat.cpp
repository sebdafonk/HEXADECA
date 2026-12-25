#include "ProjectFormat.h"

#include <decatrack/core/model/PresetFormat.h>
#include <decatrack/core/model/Project.h>
#include <decatrack/core/model/ProjectFile.h>

#include <algorithm>

namespace decatrack::model
{
    namespace
    {
        using serial::ByteReader;
        using serial::ByteWriter;

        constexpr std::uint32_t kPresetChunk = serial::makeTag ('P', 'S', 'E', 'T'); // u32 étiquettes, u8 protégé
        constexpr std::uint32_t kKitChunk = serial::makeTag ('K', 'S', 'E', 'T');    // u8 protégé

        // Pose un son sur la piste track du projet porteur, son sample dans le slot du même numéro.
        void place (Project& holder, int track, const TrackSound& sound, const PresetSample& sample)
        {
            auto placed = sound;

            if (usesSampleFile (sound.machine) && ! sample.file.empty())
            {
                if (sound.machine == MachineType::Static)
                    holder.setStaticSample (track, sample.file);
                else
                    holder.setFlexSample (track, sample.file);

                holder.setSampleSetup (sound.machine, track, sample.setup);
                placed.sampleSlot = track;
            }

            if (placed != holder.part (0, 0).track (track))
                holder.editPart (0, 0).track (track) = placed;
        }

        void take (const Project& holder, int track, TrackSound& sound, PresetSample& sample)
        {
            sound = holder.part (0, 0).track (track);
            sample = {};

            if (! usesSampleFile (sound.machine) || ! isValidFlexSlot (sound.sampleSlot))
                return;

            sample.file = sound.machine == MachineType::Static ? holder.staticSample (sound.sampleSlot)
                                                               : holder.flexSample (sound.sampleSlot);
            sample.setup = holder.sampleSetup (sound.machine, sound.sampleSlot);
            sound.sampleSlot = -1;
        }

        // Corps du premier chunk tag du fichier (après la signature et la version).
        std::optional<ByteReader> findChunk (std::span<const std::uint8_t> bytes, std::uint32_t wanted)
        {
            ByteReader r (bytes);
            std::uint32_t magic = 0, version = 0, tag = 0;
            ByteReader body;

            if (! r.u32 (magic) || ! r.u32 (version))
                return std::nullopt;

            while (r.nextChunk (tag, body))
                if (tag == wanted)
                    return body;

            return std::nullopt;
        }
    }

    std::vector<std::uint8_t> encodePreset (const Preset& preset, const std::filesystem::path& root)
    {
        Project holder;
        holder.name = preset.name;
        place (holder, 0, preset.sound, preset.sample);

        auto bytes = encodeProject (holder, root);
        ByteWriter w (bytes);
        const auto marker = w.beginChunk (kPresetChunk);
        w.u32 (preset.tags & kPresetTagMask);
        w.u8 (preset.locked ? 1 : 0);
        w.endChunk (marker);
        return bytes;
    }

    std::vector<std::uint8_t> encodeKit (const Kit& kit, const std::filesystem::path& root)
    {
        Project holder;
        holder.name = kit.name;

        for (int t = 0; t < kNumTracks; ++t)
            place (holder, t, kit.part.track (t), kit.samples[static_cast<std::size_t> (t)]);

        if (kit.part.scenes != holder.part (0, 0).scenes || kit.part.sideScene != holder.part (0, 0).sideScene)
        {
            auto& part = holder.editPart (0, 0);
            part.scenes = kit.part.scenes;
            part.sideScene = kit.part.sideScene;
        }

        auto bytes = encodeProject (holder, root);
        ByteWriter w (bytes);
        const auto marker = w.beginChunk (kKitChunk);
        w.u8 (kit.locked ? 1 : 0);
        w.endChunk (marker);
        return bytes;
    }

    std::optional<Preset> decodePreset (std::span<const std::uint8_t> bytes, const std::filesystem::path& root)
    {
        auto loaded = decodeProject (bytes, root);
        auto chunk = loaded.ok() ? findChunk (bytes, kPresetChunk) : std::nullopt;
        std::uint32_t tags = 0;
        std::uint8_t locked = 0;

        if (! chunk || ! chunk->u32 (tags) || ! chunk->u8 (locked))
            return std::nullopt;

        Preset preset;
        preset.name = loaded.project.name;
        preset.tags = tags & kPresetTagMask;
        preset.locked = locked != 0;
        take (loaded.project, 0, preset.sound, preset.sample);
        return preset;
    }

    std::optional<Kit> decodeKit (std::span<const std::uint8_t> bytes, const std::filesystem::path& root)
    {
        auto loaded = decodeProject (bytes, root);
        auto chunk = loaded.ok() ? findChunk (bytes, kKitChunk) : std::nullopt;
        std::uint8_t locked = 0;

        if (! chunk || ! chunk->u8 (locked))
            return std::nullopt;

        Kit kit;
        kit.name = loaded.project.name;
        kit.locked = locked != 0;
        kit.part = loaded.project.part (0, 0);

        for (int t = 0; t < kNumTracks; ++t)
            take (loaded.project, t, kit.part.track (t), kit.samples[static_cast<std::size_t> (t)]);

        return kit;
    }
}
