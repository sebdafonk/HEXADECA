#pragma once

// Projet en mode « Octatrack behaviour » avec deux samples, et lecture de ce que l'export écrit.

#include "AudioFileBuilder.h"
#include "ExportContext.h"

#include <decatrack/core/external/SetExport.h>
#include <decatrack/core/external/SetImport.h>
#include <decatrack/core/mod/Lfo.h>
#include <decatrack/core/model/OctaMode.h>
#include <decatrack/core/sample/AudioFileFormat.h>
#include <decatrack/core/sample/ByteSource.h>
#include <decatrack/core/session/PatternEditing.h>
#include <decatrack/core/session/SampleSettingsFile.h>

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace decatrack::test
{
    namespace fs = std::filesystem;
    using model::ParamId;

    inline std::vector<std::uint8_t> readAll (const fs::path& file)
    {
        std::ifstream in (file, std::ios::binary);
        return { std::istreambuf_iterator<char> (in), std::istreambuf_iterator<char>() };
    }

    inline bool checksumHolds (const std::vector<std::uint8_t>& bytes)
    {
        unsigned sum = 0;

        for (std::size_t i = external::kChecksumFrom; i + 2 < bytes.size(); ++i)
            sum += bytes[i];

        return bytes.size() > 24 && bytes[bytes.size() - 2] == static_cast<std::uint8_t> (sum >> 8)
               && bytes[bytes.size() - 1] == static_cast<std::uint8_t> (sum);
    }

    // Un projet en mode avec deux samples : une boucle 44,1 kHz (Flex 1) et une 48 kHz flottante (Static 3).
    struct Source
    {
        test::TempDir dir { "set-export" };
        model::Project project;

        Source()
        {
            test::FileFormat plain;
            const auto loop = dir.write ("loop.wav", test::buildAudioFile (test::makeTestSignal (1, 88200), plain));
            test::FileFormat other;
            other.sampleRate = 48000.0;
            other.bitsPerSample = 32;
            other.isFloat = true;
            const auto hit = dir.path() / fs::path (L"h\u00e9.wav"); // nom accentué
            fs::rename (dir.write ("hit.wav", test::buildAudioFile (test::makeTestSignal (2, 4800), other)), hit);

            project.name = "Mon projet";
            model::setOctaMode (project, true);
            project.setFlexSample (0, session::utf8FromPath (loop));
            project.setStaticSample (2, session::utf8FromPath (hit));

            auto setup = project.sampleSetup (model::MachineType::Flex, 0);
            setup.bpm = 120.0f;
            setup.points = { { 0.0f, 0.25f }, { 0.25f, 0.5f, 0.375f }, { 0.5f, 1.0f } };
            setup.slices = 3;
            setup.gainDb = 6.0f;
            project.setSampleSetup (model::MachineType::Flex, 0, setup);
        }

        external::SetExportResult run() const { return external::exportSet (project, dir.path() / "out"); }
    };

    inline external::ImportResult reimport (const external::SetExportResult& exported)
    {
        external::ImportOptions options;
        options.octatrack = true;
        return external::importProject (exported.projectFolder, options);
    }
}

