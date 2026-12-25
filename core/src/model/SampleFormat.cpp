#include "ProjectFormat.h"

#include <decatrack/core/model/Project.h>

#include <string>

namespace decatrack::model::format
{
    namespace
    {
        template <typename Files, typename Setups>
        void writeList (serial::ByteWriter& w, std::uint8_t list, const Files& files, const Setups& setups)
        {
            for (std::size_t slot = 0; slot < setups.size(); ++slot)
            {
                const bool recorder = slot >= files.size(); // module 2.9 : des réglages sans fichier

                if (! recorder)
                {
                    if (files[slot].empty())
                        continue;

                    const auto marker = w.beginChunk (kSampleFile);
                    w.u8 (list);
                    w.u16 (static_cast<std::uint16_t> (slot));
                    w.string (files[slot]);
                    w.endChunk (marker);
                }

                // Réglages après le fichier : à la lecture, SMPL remet le slot à zéro, puis SSET.
                if (const auto& setup = setups[slot]; ! setup.isDefault())
                {
                    const auto setupMarker = w.beginChunk (kSampleSetup);
                    w.u8 (list);
                    w.u16 (static_cast<std::uint16_t> (slot));
                    w.u8 (static_cast<std::uint8_t> (setup.slices));
                    w.f32 (setup.bpm);
                    w.endChunk (setupMarker);

                    if (setup.transientDb > 0.0f) // seuil TRES, avant les slices qu'il a placées
                    {
                        const auto tresMarker = w.beginChunk (kTransientDb);
                        w.u8 (list);
                        w.u16 (static_cast<std::uint16_t> (slot));
                        w.f32 (setup.transientDb);
                        w.endChunk (tresMarker);
                    }

                    if (! setup.points.empty()) // slices libres, après SSET
                    {
                        const auto pointsMarker = w.beginChunk (kSlicePoints);
                        w.u8 (list);
                        w.u16 (static_cast<std::uint16_t> (slot));
                        w.u8 (static_cast<std::uint8_t> (setup.points.size()));

                        for (const auto& s : setup.points)
                        {
                            w.f32 (s.start);
                            w.f32 (s.end);
                            w.f32 (s.loop);
                            w.u8 (s.reverse ? 1 : 0);
                            w.f32 (s.gain);
                        }

                        w.endChunk (pointsMarker);
                    }

                    if (! setup.attributesDefault()) // attributs du sample, après les slices
                    {
                        const auto attributeMarker = w.beginChunk (kSampleAttributes);
                        w.u8 (list);
                        w.u16 (static_cast<std::uint16_t> (slot));
                        w.f32 (setup.gainDb);
                        w.u8 (static_cast<std::uint8_t> (setup.loopMode));
                        w.u8 (static_cast<std::uint8_t> (setup.stretchMode));
                        w.f32 (setup.trimStart);
                        w.f32 (setup.trimEnd);
                        w.f32 (setup.loopPoint);
                        w.u8 (static_cast<std::uint8_t> (setup.trigQuant));
                        w.endChunk (attributeMarker);
                    }
                }
            }
        }

        bool machineOfList (std::uint8_t list, MachineType& machine) noexcept
        {
            if (list == kFlexList) { machine = MachineType::Flex; return true; }
            if (list == kStaticList) { machine = MachineType::Static; return true; }
            return false;
        }
    }

    void writeSampleList (serial::ByteWriter& w, const SampleList& list)
    {
        writeList (w, kFlexList, list.flex, list.flexSetup);
        writeList (w, kStaticList, list.statics, list.staticSetup);
    }

    bool readSampleFile (serial::ByteReader& body, Project& project)
    {
        std::uint8_t list = 0;
        std::uint16_t slot = 0;
        std::string file;

        if (! body.u8 (list) || ! body.u16 (slot) || ! body.string (file, kMaxSamplePathBytes))
            return false;

        if (list == kFlexList)
            project.setFlexSample (slot, std::move (file));
        else if (list == kStaticList)
            project.setStaticSample (slot, std::move (file));

        return true;
    }

    bool readSlicePoints (serial::ByteReader& body, Project& project)
    {
        std::uint8_t list = 0, count = 0;
        std::uint16_t slot = 0;

        if (! body.u8 (list) || ! body.u16 (slot) || ! body.u8 (count))
            return false;

        SampleSetup setup;

        for (int i = 0; i < count; ++i)
        {
            Slice s;
            std::uint8_t reverse = 0;

            if (! body.f32 (s.start) || ! body.f32 (s.end) || ! body.f32 (s.loop) || ! body.u8 (reverse) || ! body.f32 (s.gain))
                return false;

            s.reverse = reverse != 0;
            setup.points.push_back (s);
        }

        if (MachineType machine {}; machineOfList (list, machine))
        {
            const auto& before = project.sampleSetup (machine, slot); // SSET et STRS, lus avant
            setup.bpm = before.bpm;
            setup.transientDb = before.transientDb;
            project.setSampleSetup (machine, slot, setup);
        }

        return true;
    }

    bool readTransientDb (serial::ByteReader& body, Project& project)
    {
        std::uint8_t list = 0;
        std::uint16_t slot = 0;
        float db = 0.0f;

        if (! body.u8 (list) || ! body.u16 (slot) || ! body.f32 (db))
            return false;

        if (MachineType machine {}; machineOfList (list, machine))
        {
            auto setup = project.sampleSetup (machine, slot);
            setup.transientDb = db;
            project.setSampleSetup (machine, slot, setup);
        }

        return true;
    }

    bool readSampleSetup (serial::ByteReader& body, Project& project)
    {
        std::uint8_t list = 0, slices = 0;
        std::uint16_t slot = 0;
        float bpm = 0.0f;

        if (! body.u8 (list) || ! body.u16 (slot) || ! body.u8 (slices) || ! body.f32 (bpm))
            return false;

        if (MachineType machine {}; machineOfList (list, machine))
            project.setSampleSetup (machine, slot, makeSampleSetup (slices, bpm));

        return true;
    }

    bool readSampleAttributes (serial::ByteReader& body, Project& project)
    {
        std::uint8_t list = 0, loop = 0, stretch = 0, quant = 0;
        std::uint16_t slot = 0;
        SampleSetup read;

        if (! body.u8 (list) || ! body.u16 (slot) || ! body.f32 (read.gainDb) || ! body.u8 (loop) || ! body.u8 (stretch)
            || ! body.f32 (read.trimStart) || ! body.f32 (read.trimEnd) || ! body.f32 (read.loopPoint) || ! body.u8 (quant))
            return false;

        read.loopMode = static_cast<LoopMode> (loop);
        read.stretchMode = static_cast<StretchMode> (stretch);
        read.trigQuant = quant;

        if (MachineType machine {}; machineOfList (list, machine))
        {
            auto setup = project.sampleSetup (machine, slot);
            copyAttributes (read, setup);
            project.setSampleSetup (machine, slot, setup);
        }

        return true;
    }
}
