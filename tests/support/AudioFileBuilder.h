#pragma once

#include <decatrack/core/render/AudioBuffer.h>

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace decatrack::test
{
    // Fabrique des fichiers WAV / AIFF / AIFF-C de tous formats pour les tests du décodeur,
    // indépendamment de l'écrivain du banc (qui ne fait que PCM 16/24 et float 32).
    enum class Container
    {
        Wav,
        WavExtensible,
        Aiff,
        Aifc,
    };

    struct FileFormat
    {
        Container container = Container::Wav;
        int bitsPerSample = 16;
        bool isFloat = false;
        std::string compression = "NONE"; // AIFF-C : NONE, twos, sowt, in24, in32, fl32, fl64...
        double sampleRate = 44100.0;
    };

    // Encode le tampon. Les entiers sont quantifiés comme le décodeur (x * (2^(n-1) - 1), arrondi).
    std::vector<std::uint8_t> buildAudioFile (const render::MultiChannelBuffer& audio, const FileFormat& format);

    // Pas de quantification du format (0 pour les flottants 32 bits, ~1e-7 pour 64 bits relus en float).
    double quantisationTolerance (const FileFormat& format);

    // Flottant étendu 80 bits big-endian (fréquence AIFF).
    void writeExtended80 (double value, std::uint8_t* out);

    // Signal de test déterministe, différent par canal, dans [-1, 1].
    render::MultiChannelBuffer makeTestSignal (int numChannels, std::int64_t numFrames);

    // Dossier temporaire neuf et propre à l'instance (name ne sert qu'à le reconnaître), effacé à la destruction.
    class TempDir
    {
    public:
        explicit TempDir (const std::string& name);
        ~TempDir();

        TempDir (const TempDir&) = delete;
        TempDir& operator= (const TempDir&) = delete;

        const std::filesystem::path& path() const noexcept { return directory; }

        // Écrit des octets dans un fichier du dossier ; renvoie son chemin.
        std::filesystem::path write (const std::string& fileName, const std::vector<std::uint8_t>& bytes) const;

    private:
        std::filesystem::path directory;
    };
}
