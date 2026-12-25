#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace decatrack::serial
{
    // Briques du format binaire de DecaTrack (thread message seulement, alloue librement).
    //
    // Tout est en little-endian, indépendamment de la machine. Les flottants sont écrits bit à bit :
    // une valeur relue est identique à la valeur écrite.
    //
    // Les données sont rangées en chunks : tag (u32) | taille du contenu (u32) | contenu.
    // Un lecteur saute les chunks qu'il ne connaît pas, et un chunk absent laisse la valeur par
    // défaut : c'est ce qui rend la lecture tolérante d'une version de format à l'autre.

    constexpr std::uint32_t makeTag (char a, char b, char c, char d) noexcept
    {
        return static_cast<std::uint32_t> (static_cast<unsigned char> (a))
             | static_cast<std::uint32_t> (static_cast<unsigned char> (b)) << 8
             | static_cast<std::uint32_t> (static_cast<unsigned char> (c)) << 16
             | static_cast<std::uint32_t> (static_cast<unsigned char> (d)) << 24;
    }

    class ByteWriter
    {
    public:
        explicit ByteWriter (std::vector<std::uint8_t>& destination) : out (destination) {}

        void u8 (std::uint8_t v);
        void u16 (std::uint16_t v);
        void u32 (std::uint32_t v);
        void i32 (std::int32_t v);
        void f32 (float v);
        void f64 (double v);
        void string (std::string_view s); // u32 longueur + octets UTF-8

        // Ouvre un chunk ; endChunk écrit sa taille une fois le contenu écrit.
        [[nodiscard]] std::size_t beginChunk (std::uint32_t tag);
        void endChunk (std::size_t marker);

    private:
        std::vector<std::uint8_t>& out;
    };

    class ByteReader
    {
    public:
        ByteReader() = default;
        explicit ByteReader (std::span<const std::uint8_t> bytes) : data (bytes) {}

        // Renvoient false (et passent le lecteur en échec) s'il manque des octets.
        bool u8 (std::uint8_t& v);
        bool u16 (std::uint16_t& v);
        bool u32 (std::uint32_t& v);
        bool i32 (std::int32_t& v);
        bool f32 (float& v);
        bool f64 (double& v);
        bool string (std::string& s, std::size_t maxLength = 4096);

        // Lit le prochain chunk : son tag, et un lecteur limité à son contenu. Le lecteur courant
        // passe au chunk suivant. Renvoie false à la fin des données ou si le chunk est tronqué.
        bool nextChunk (std::uint32_t& tag, ByteReader& body);

        bool atEnd() const noexcept { return position >= data.size(); }
        bool failed() const noexcept { return hasFailed; }
        std::size_t remaining() const noexcept { return data.size() - position; }

    private:
        bool take (std::size_t count, const std::uint8_t*& bytes);

        std::span<const std::uint8_t> data;
        std::size_t position = 0;
        bool hasFailed = false;
    };
}
