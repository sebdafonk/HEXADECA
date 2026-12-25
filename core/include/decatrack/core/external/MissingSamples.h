#pragma once

#include "SetImport.h"

#include <filesystem>
#include <string_view>

namespace decatrack::external
{
    // Journal des samples introuvables : ajoute à la fin de logFile (créé au besoin, UTF-8) une entrée
    // pour cet import, avec tous les chemins qui manquent, ou « none ». date : texte de l'appelant.
    // false : écriture impossible. Jamais sur le thread audio.
    bool appendMissingSamples (const std::filesystem::path& logFile, const ImportReport& report,
                               const std::filesystem::path& projectFolder, std::string_view date);
}
