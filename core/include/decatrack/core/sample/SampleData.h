#pragma once

#include "AudioFileFormat.h"
#include "ByteSource.h"
#include "../render/AudioBuffer.h"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace decatrack::sample
{
    // Sample Flex : fichier entier décodé en float 32 bits, en RAM, immuable une fois construit.
    // Partagé (std::shared_ptr) entre les slots, les pistes et les instances via SampleCache.
    // La fréquence du fichier est gardée telle quelle : la voix (module 1.2) corrige la vitesse
    // de lecture par le rapport sampleRate / fréquence de l'hôte.
    struct SampleData
    {
        std::filesystem::path file;
        AudioFileInfo info;                // en-tête du fichier d'origine
        render::MultiChannelBuffer audio;  // planaire, info.numChannelsKept() canaux

        int numChannels() const noexcept { return audio.numChannels(); }
        std::int64_t numFrames() const noexcept { return audio.numFrames(); }
        double sampleRate() const noexcept { return info.sampleRate; }

        // Octets de RAM occupés par l'audio.
        std::size_t memoryBytes() const noexcept { return bytesFor (numChannels(), numFrames()); }

        static std::size_t bytesFor (int numChannels, std::int64_t numFrames) noexcept
        {
            return static_cast<std::size_t> (numChannels) * static_cast<std::size_t> (numFrames) * sizeof (float);
        }
    };

    // Un tampon écrit par le thread audio et lu par ses voix : le recorder d'une piste (module 2.9).
    struct LiveBuffer
    {
        const float* channels[2] { nullptr, nullptr };
        std::int64_t numFrames = 0; // enregistré, ou durée prévue pendant l'enregistrement
        double sampleRate = 0.0;
        bool playable = false;      // false : vide, aucune nouvelle note
    };

    // Décode un fichier en SampleData (thread de chargement). nullptr et error rempli en cas d'échec.
    std::unique_ptr<SampleData> loadSampleData (const std::filesystem::path& file, std::string& error);

    // Sample Static : fichier lu en streaming. Garde l'en-tête, le fichier ouvert, et le début et la fin
    // du son décodés (preload), que l'audio joue tout de suite (à l'endroit comme à l'envers) pendant
    // que le thread de streaming lit la suite.
    //
    // Partagé par std::shared_ptr : le tableau des slots en tient une référence, et chaque flux
    // (StaticStream) qui le joue en tient une autre côté thread de streaming. Il n'est donc jamais
    // détruit sur le thread audio, ni pendant qu'un flux le lit.
    class StaticSample : public std::enable_shared_from_this<StaticSample>
    {
    public:
        // Thread de chargement. preloadFrames : trames décodées d'avance au début, et autant à la fin
        // (au plus la longueur du fichier en tout).
        static std::shared_ptr<StaticSample> open (const std::filesystem::path& file, std::int64_t preloadFrames,
                                                   std::string& error);

        StaticSample (const StaticSample&) = delete;
        StaticSample& operator= (const StaticSample&) = delete;

        // Tous threads (immuable).
        const std::filesystem::path& file() const noexcept { return path; }
        const AudioFileInfo& info() const noexcept { return header; }
        int numChannels() const noexcept { return preloaded.numChannels(); }
        std::int64_t numFrames() const noexcept { return header.numFrames; }
        double sampleRate() const noexcept { return header.sampleRate; }
        std::int64_t preloadFrames() const noexcept { return preloaded.numFrames(); }
        const float* preloadChannel (int channel) const noexcept { return preloaded.channel (channel); }
        std::int64_t tailStart() const noexcept { return header.numFrames - tail.numFrames(); }

        // Trames en mémoire à la suite de frame (frame comprise), vers l'avant ou vers le début. 0 : frame
        // n'est pas préchargée ; sinon channels[c] pointe sur la trame frame du canal c.
        std::int64_t residentFrames (std::int64_t frame, bool backwards,
                                     const float* (&channels)[kMaxSampleChannels]) const noexcept;

        // Thread de streaming uniquement (le fichier a une seule position de lecture).
        bool readFrames (std::int64_t startFrame, std::int64_t count, float* const* dest,
                         std::vector<std::uint8_t>& scratch) const;

    private:
        StaticSample() = default;

        std::filesystem::path path;
        AudioFileInfo header;
        render::MultiChannelBuffer preloaded; // [0, preloadFrames)
        render::MultiChannelBuffer tail;      // [tailStart, numFrames), sans recouvrir le début
        mutable FileByteSource source;
    };
}
