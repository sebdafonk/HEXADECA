#pragma once

// Interne à l'export : un fichier du réservoir AUDIO (ExportSamples.cpp, ExportAudio.cpp).

#include "ExportContext.h"

#include <string>

namespace decatrack::external
{
    struct Exported
    {
        std::string name;
        std::int64_t frames = 0;
        double seconds = 0.0;
        double bytes = 0.0; // en mémoire
        bool present = false;
    };

    std::string toLatin1 (const std::string& utf8); // ce qui n'y tient pas devient « _ »
    std::string latin1ToUtf8 (const std::string& text);
    std::string lowerCase (std::string text);

    // Écrit le sample dans folder sous le nom stem : copié tel quel s'il convient à la machine, sinon converti.
    bool writeAudioFile (const std::filesystem::path& source, const std::filesystem::path& folder, const std::string& stem,
                         Exported& result, SetExportReport& report);
}
