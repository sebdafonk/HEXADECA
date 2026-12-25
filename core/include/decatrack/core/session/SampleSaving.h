#pragma once

#include "../render/AudioBuffer.h"

#include <filesystem>
#include <string>

namespace decatrack::session
{
    // Enregistrement des échantillons édités (éditeur de sample). Thread message seulement.

    // « <dossier>/<nom> <suffixe> 01.wav », 02... : le premier nom libre à côté de sampleFile.
    std::filesystem::path freeSiblingPath (const std::filesystem::path& sampleFile, const std::string& suffix);

    // WAV PCM 24 bits (au plus deux canaux). false : écriture impossible.
    bool saveSampleFile (const std::filesystem::path& file, const render::MultiChannelBuffer& audio, double sampleRate);
}
