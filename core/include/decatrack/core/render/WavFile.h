#pragma once

#include "AudioBuffer.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <vector>

namespace decatrack::render
{
    // Fichiers WAV sans JUCE (thread message seulement, alloue librement).
    //
    // Écriture en little-endian explicite, indépendante de la machine. Format :
    // - PCM 16 bits mono ou stéréo : en-tête « fmt » classique (16 octets) ;
    // - PCM 24 bits, float 32 bits ou plus de 2 canaux : WAVE_FORMAT_EXTENSIBLE (40 octets),
    //   masque de canaux 0 au-delà de 2 canaux (pas d'affectation d'enceintes : ce sont des bus) ;
    // - float 32 bits : chunk « fact » en plus, comme le demande la spécification.
    // Conversion vers le PCM : écrêtage à [-1, 1], arrondi au plus proche, NaN -> 0.

    enum class WavSampleFormat
    {
        Pcm16,
        Pcm24,
        Float32,
    };

    constexpr int bitsPerSample (WavSampleFormat format) noexcept
    {
        return format == WavSampleFormat::Pcm16 ? 16 : (format == WavSampleFormat::Pcm24 ? 24 : 32);
    }

    inline constexpr std::uint16_t kWavFormatPcm = 1;
    inline constexpr std::uint16_t kWavFormatFloat = 3;
    inline constexpr std::uint16_t kWavFormatExtensible = 0xFFFE;

    // Encode numFrames échantillons de chaque canal (planaire) en un fichier WAV complet.
    // Renvoie un vecteur vide si les arguments sont invalides ou si le fichier dépasserait 4 Gio.
    std::vector<std::uint8_t> encodeWav (std::span<const float* const> channels, std::int64_t numFrames,
                                         int sampleRate, WavSampleFormat format);

    // Encode les canaux [firstChannel, firstChannel + numChannels) d'un tampon.
    std::vector<std::uint8_t> encodeWav (const MultiChannelBuffer& buffer, int firstChannel, int numChannels,
                                         int sampleRate, WavSampleFormat format);

    // Ce qu'annonce l'en-tête d'un fichier WAV.
    struct WavInfo
    {
        bool valid = false;
        std::uint16_t formatTag = 0;    // tel qu'écrit (1, 3 ou 0xFFFE)
        std::uint16_t sampleType = 0;   // 1 (PCM) ou 3 (float), sous-format compris
        int numChannels = 0;
        int sampleRate = 0;
        int bitsPerSample = 0;
        int blockAlign = 0;
        std::uint32_t byteRate = 0;
        std::uint32_t channelMask = 0;  // 0 si absent
        std::uint32_t riffSize = 0;
        std::int64_t numFrames = 0;
        std::int64_t factFrames = -1;   // -1 : pas de chunk « fact »
        std::size_t dataOffset = 0;
        std::size_t dataSize = 0;
    };

    WavInfo parseWav (std::span<const std::uint8_t> bytes);

    // Relit tous les canaux dans out (décodeur de sample/AudioFileFormat.h : PCM 8 à 32 bits, float 32/64).
    // Renvoie false si le fichier est refusé.
    bool decodeWav (std::span<const std::uint8_t> bytes, MultiChannelBuffer& out);

    bool writeBinaryFile (const std::filesystem::path& file, std::span<const std::uint8_t> bytes);
    std::vector<std::uint8_t> readBinaryFile (const std::filesystem::path& file);
}
