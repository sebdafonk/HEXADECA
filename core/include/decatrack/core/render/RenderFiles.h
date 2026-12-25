#pragma once

#include "AudioBuffer.h"
#include "WavFile.h"

#include <filesystem>
#include <string>
#include <vector>

namespace decatrack::render
{
    // Écriture d'un rendu sur disque (thread message seulement).

    // Nom d'un bus de sortie : « Main » pour le bus 0, « T1 » .. « T<kNumTracks> » ensuite.
    std::string outputBusName (int bus);

    // Un WAV stéréo par bus : <dossier>/<prefixe>Main.wav, <prefixe>T1.wav...
    // Le dossier est créé s'il manque. Renvoie les fichiers écrits (vide en cas d'échec).
    std::vector<std::filesystem::path> writeBusWavs (const MultiChannelBuffer& buffer,
                                                     const std::filesystem::path& directory,
                                                     const std::string& prefix,
                                                     int sampleRate, WavSampleFormat format);

    // Un seul WAV avec tous les canaux du tampon (kNumOutputChannels pour un rendu complet).
    bool writeMultichannelWav (const MultiChannelBuffer& buffer, const std::filesystem::path& file,
                               int sampleRate, WavSampleFormat format);
}
