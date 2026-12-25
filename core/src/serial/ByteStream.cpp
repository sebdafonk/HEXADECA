#include <decatrack/core/serial/ByteStream.h>

#include <bit>
#include <cassert>
#include <limits>

namespace decatrack::serial
{
    namespace
    {
        template <typename U>
        void writeLittleEndian (std::vector<std::uint8_t>& out, U value)
        {
            for (std::size_t i = 0; i < sizeof (U); ++i)
                out.push_back (static_cast<std::uint8_t> (value >> (8 * i)));
        }

        template <typename U>
        U readLittleEndian (const std::uint8_t* bytes) noexcept
        {
            U value = 0;

            for (std::size_t i = 0; i < sizeof (U); ++i)
                value = static_cast<U> (value | static_cast<U> (static_cast<U> (bytes[i]) << (8 * i)));

            return value;
        }
    }

    // ---- ByteWriter ---------------------------------------------------------------------------

    void ByteWriter::u8 (std::uint8_t v) { out.push_back (v); }
    void ByteWriter::u16 (std::uint16_t v) { writeLittleEndian (out, v); }
    void ByteWriter::u32 (std::uint32_t v) { writeLittleEndian (out, v); }
    void ByteWriter::i32 (std::int32_t v) { writeLittleEndian (out, static_cast<std::uint32_t> (v)); }
    void ByteWriter::f32 (float v) { writeLittleEndian (out, std::bit_cast<std::uint32_t> (v)); }
    void ByteWriter::f64 (double v) { writeLittleEndian (out, std::bit_cast<std::uint64_t> (v)); }

    void ByteWriter::string (std::string_view s)
    {
        u32 (static_cast<std::uint32_t> (s.size()));
        out.insert (out.end(), s.begin(), s.end());
    }

    std::size_t ByteWriter::beginChunk (std::uint32_t tag)
    {
        u32 (tag);
        const auto marker = out.size();
        u32 (0); // taille, corrigée par endChunk
        return marker;
    }

    void ByteWriter::endChunk (std::size_t marker)
    {
        assert (marker + 4 <= out.size());
        const auto size = out.size() - (marker + 4);
        assert (size <= std::numeric_limits<std::uint32_t>::max());

        for (std::size_t i = 0; i < 4; ++i)
            out[marker + i] = static_cast<std::uint8_t> (static_cast<std::uint32_t> (size) >> (8 * i));
    }

    // ---- ByteReader ---------------------------------------------------------------------------

    bool ByteReader::take (std::size_t count, const std::uint8_t*& bytes)
    {
        if (hasFailed || count > remaining())
        {
            hasFailed = true;
            return false;
        }

        bytes = data.data() + position;
        position += count;
        return true;
    }

    bool ByteReader::u8 (std::uint8_t& v)
    {
        const std::uint8_t* b = nullptr;
        if (! take (1, b)) return false;
        v = b[0];
        return true;
    }

    bool ByteReader::u16 (std::uint16_t& v)
    {
        const std::uint8_t* b = nullptr;
        if (! take (2, b)) return false;
        v = readLittleEndian<std::uint16_t> (b);
        return true;
    }

    bool ByteReader::u32 (std::uint32_t& v)
    {
        const std::uint8_t* b = nullptr;
        if (! take (4, b)) return false;
        v = readLittleEndian<std::uint32_t> (b);
        return true;
    }

    bool ByteReader::i32 (std::int32_t& v)
    {
        std::uint32_t u = 0;
        if (! u32 (u)) return false;
        v = static_cast<std::int32_t> (u);
        return true;
    }

    bool ByteReader::f32 (float& v)
    {
        std::uint32_t u = 0;
        if (! u32 (u)) return false;
        v = std::bit_cast<float> (u);
        return true;
    }

    bool ByteReader::f64 (double& v)
    {
        const std::uint8_t* b = nullptr;
        if (! take (8, b)) return false;
        v = std::bit_cast<double> (readLittleEndian<std::uint64_t> (b));
        return true;
    }

    bool ByteReader::string (std::string& s, std::size_t maxLength)
    {
        std::uint32_t length = 0;
        if (! u32 (length)) return false;

        if (length > maxLength)
        {
            hasFailed = true;
            return false;
        }

        const std::uint8_t* b = nullptr;
        if (! take (length, b)) return false;

        s.assign (reinterpret_cast<const char*> (b), length);
        return true;
    }

    bool ByteReader::nextChunk (std::uint32_t& tag, ByteReader& body)
    {
        if (hasFailed || atEnd())
            return false;

        std::uint32_t size = 0;
        const std::uint8_t* b = nullptr;

        if (! u32 (tag) || ! u32 (size) || ! take (size, b))
            return false;

        body = ByteReader (std::span<const std::uint8_t> (b, size));
        return true;
    }
}
