#pragma once

#include "ByteSource.h"
#include "../Constants.h"
#include "../render/AudioBuffer.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace decatrack::sample
{
    // Lecture des fichiers audio non compressés, sans JUCE : WAV (RIFF) et AIFF / AIFF-C.
    // Hors thread audio : ces fonctions lisent le disque et peuvent allouer.
    //
    // Formats gérés :
    // - WAV : PCM entier 8 (non signé), 16, 24, 32 bits ; float 32 et 64 bits ; WAVE_FORMAT_EXTENSIBLE.
    // - AIFF : PCM entier signé big-endian, 8 à 32 bits.
    // - AIFF-C : NONE, twos, in24, in32 (big-endian), sowt (little-endian), fl32 / FL32, fl64 / FL64.
    // Un échantillon logé dans un conteneur plus large (20 bits dans 3 octets) est aligné à gauche :
    // il est lu à la taille du conteneur.
    //
    // Mise à l'échelle des entiers : valeur / (2^(n-1) - 1), comme l'écrivain WAV du banc (0.4) :
    // un aller-retour float -> PCM -> float y est exact au demi-pas de quantification près.

    enum class AudioFileType
    {
        Unknown,
        Wav,
        Aiff,
        Aifc,
    };

    enum class SampleEncoding
    {
        SignedInt,
        UnsignedInt, // WAV 8 bits
        Float,
    };

    // Ce qu'annonce l'en-tête d'un fichier, et où sont les données brutes (entrelacées).
    struct AudioFileInfo
    {
        bool valid = false;
        std::string error;                 // raison du refus (en français), vide si valide

        AudioFileType type = AudioFileType::Unknown;
        SampleEncoding encoding = SampleEncoding::SignedInt;
        bool bigEndian = false;
        int numChannels = 0;               // canaux du fichier
        double sampleRate = 0.0;           // AIFF : flottant 80 bits converti
        int bitsPerSample = 0;             // bits annoncés
        int bytesPerSample = 0;            // taille du conteneur
        int bytesPerFrame = 0;             // bytesPerSample * numChannels
        std::int64_t numFrames = 0;
        std::uint64_t dataOffset = 0;      // position de la première trame dans le fichier

        // Canaux gardés au chargement : au plus kMaxSampleChannels.
        int numChannelsKept() const noexcept { return numChannels < kMaxSampleChannels ? numChannels : kMaxSampleChannels; }
    };

    // Limites de cohérence : au-delà, le fichier est refusé comme corrompu.
    inline constexpr double kMinFileSampleRate = 1000.0;
    inline constexpr double kMaxFileSampleRate = 768000.0;
    inline constexpr int kMaxFileChannels = 64;

    // Reconnaît le type (WAV ou AIFF) et lit l'en-tête. Ne lit pas les données audio.
    AudioFileInfo parseAudioFile (ByteSource& source);

    // Convertit numFrames trames brutes entrelacées en float planaire. dest[c] reçoit le canal c du
    // fichier, pour c < numDestChannels (au plus info.numChannels). Sans allocation.
    void convertFrames (const AudioFileInfo& info, const std::uint8_t* raw, std::int64_t numFrames,
                        float* const* dest, int numDestChannels) noexcept;

    // Lit et convertit [startFrame, startFrame + numFrames) dans dest (voir convertFrames).
    // scratch est agrandi au besoin (thread de travail). Renvoie false si la lecture échoue.
    bool readFrames (ByteSource& source, const AudioFileInfo& info, std::int64_t startFrame, std::int64_t numFrames,
                     float* const* dest, int numDestChannels, std::vector<std::uint8_t>& scratch);

    // Lit tout le fichier dans out (canaux gardés : info.numChannelsKept(), ou tous si keepAllChannels).
    // Renvoie l'en-tête ; en cas d'échec de lecture, valid = false et error est rempli.
    AudioFileInfo decodeAudioFile (ByteSource& source, render::MultiChannelBuffer& out, bool keepAllChannels = false);

    // Analyseurs par format, appelés par parseAudioFile (header = 12 premiers octets du fichier).
    AudioFileInfo parseWavFile (ByteSource& source);
    AudioFileInfo parseAiffFile (ByteSource& source);

    // Flottant étendu IEEE 754 80 bits big-endian (fréquence d'un AIFF) vers double. 0 si invalide.
    double readExtended80 (const std::uint8_t* bytes) noexcept;
}
