#include "ExportAudio.h"

#include <decatrack/core/render/WavFile.h>
#include <decatrack/core/session/PatternEditing.h>
#include <decatrack/core/session/SampleSettingsFile.h>
#include <decatrack/core/session/SliceEditing.h>

#include <algorithm>
#include <map>
#include <set>

// Réservoir AUDIO du Set (fichiers : ExportAudio.cpp), un .ot par fichier, et markers (trim, boucle,
// slices).
namespace decatrack::external
{
    namespace
    {
        namespace fs = std::filesystem;

        constexpr double kFlexMemoryBytes = 80.0 * 1024.0 * 1024.0; // mémoire Flex de la machine, environ

        // Nom libre dans AUDIO : deux samples ne partagent pas un nom (le .ot est nommé d'après lui).
        std::string freeStem (const std::string& stem, std::set<std::string>& taken)
        {
            auto candidate = stem.empty() ? std::string ("sample") : stem;

            for (int n = 2; ! taken.insert (lowerCase (candidate)).second; ++n)
                candidate = stem + " " + std::to_string (n);

            return candidate;
        }

        model::MachineType machineOf (bool isStatic) noexcept
        {
            return isStatic ? model::MachineType::Static : model::MachineType::Flex;
        }
    }

    int SamplePool::emptySlot (bool isStatic) const noexcept
    {
        for (int slot = kSetSlots - 1; slot >= 0; --slot)
            if (std::none_of (samples.begin(), samples.end(),
                              [&] (const ExportedSample& s) { return s.isStatic == isStatic && s.slot == slot; }))
                return slot;

        return 0;
    }

    bool writeAudioPool (const model::Project& project, const fs::path& folder, SamplePool& pool, SetExportReport& report,
                         const std::function<bool()>& step)
    {
        std::map<std::string, Exported> files; // fichier d'origine -> ce qui est dans AUDIO
        std::set<std::string> stems;
        double flexBytes = 0.0;

        for (const bool isStatic : { false, true })
            for (int slot = 0; slot < kSetSlots; ++slot)
            {
                const auto& stored = isStatic ? project.staticSample (slot) : project.flexSample (slot);

                if (stored.empty())
                    continue;

                if (! step())
                    return false;

                const auto& setup = project.sampleSetup (machineOf (isStatic), slot);
                auto found = files.find (stored);

                if (found == files.end())
                {
                    const auto source = session::pathFromUtf8 (stored);
                    const auto stem = freeStem (toLatin1 (session::utf8FromPath (source.stem())), stems);
                    Exported exported;
                    exported.name = stem + ".wav";
                    std::error_code error;

                    if (! fs::is_regular_file (source, error))
                        report.missingSamples.push_back (stored);
                    else if (! writeAudioFile (source, folder, stem, exported, report))
                        report.failedSamples.push_back (stored);
                    else
                    {
                        ++report.samples;
                        const auto settings = session::encodeSampleSettings (setup, exported.frames, exported.seconds);
                        const auto file = folder / session::pathFromUtf8 (latin1ToUtf8 (stem + ".ot"));

                        if (! render::writeBinaryFile (file, settings))
                            report.failedSamples.push_back (session::utf8FromPath (file));
                    }

                    found = files.emplace (stored, exported).first;
                }

                const auto& file = found->second;
                flexBytes += isStatic ? 0.0 : file.bytes;
                pool.samples.push_back ({ isStatic, slot, file.name, file.frames, file.seconds, file.present });

                report.leave ("reversed slices", std::count_if (setup.points.begin(), setup.points.end(),
                                                                [] (const model::Slice& s) { return s.reverse; }) > 0 ? 1 : 0);
                report.leave ("slice gain", std::count_if (setup.points.begin(), setup.points.end(),
                                                           [] (const model::Slice& s) { return s.gain != 1.0f; }) > 0 ? 1 : 0);
                report.approximate ("trig quantize of a sample: in its .ot file only",
                                    setup.trigQuant != model::kTrigQuantDirect ? 1 : 0);
            }

        if (flexBytes > kFlexMemoryBytes)
            report.notes.push_back ("Flex samples are larger than the machine's memory (about 80 MB): some will not load."
                                    " Move long ones to Static slots.");

        return true;
    }

    Bytes markersFile (const model::Project& project, const SamplePool& pool)
    {
        auto out = blankMarkers();

        const auto put32 = [&out] (std::size_t at, std::uint32_t v)
        {
            for (int i = 0; i < 4; ++i)
                out[at + static_cast<std::size_t> (i)] = static_cast<std::uint8_t> (v >> (24 - 8 * i));
        };

        for (const auto& sample : pool.samples)
        {
            if (! sample.present)
                continue;

            const auto index = (sample.isStatic ? kFlexMarkerEntries : 0) + static_cast<std::size_t> (sample.slot);
            const auto at = kHeaderBytes + index * kMarkerBytes;
            const auto setup = session::withFreeSlices (project.sampleSetup (machineOf (sample.isStatic), sample.slot));
            const auto frame = [&] (float fraction)
            {
                return static_cast<std::uint32_t> (model::frameOfFraction (sample.frames, fraction));
            };

            put32 (at, frame (setup.trimStart));
            put32 (at + 4, frame (setup.trimEnd));
            put32 (at + 8, frame (setup.loopPoint >= 0.0f ? setup.loopPoint : setup.trimStart));

            const auto count = std::min<std::size_t> (setup.points.size(), model::kMaxSlices);

            for (std::size_t i = 0; i < count; ++i)
            {
                const auto& slice = setup.points[i];
                put32 (at + 12 + i * 12, frame (slice.start));
                put32 (at + 16 + i * 12, frame (slice.end));
                put32 (at + 20 + i * 12, slice.loop >= 0.0f ? frame (slice.loop) : 0xFFFFFFFFu);
            }

            put32 (at + kMarkerBytes - 4, static_cast<std::uint32_t> (count));
        }

        writeChecksum (out);
        return out;
    }
}
