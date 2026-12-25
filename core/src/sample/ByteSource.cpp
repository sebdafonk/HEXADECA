#include <decatrack/core/sample/ByteSource.h>

#include <cstring>

namespace decatrack::sample
{
    namespace
    {
        bool seekTo (std::FILE* f, std::uint64_t offset) noexcept
        {
           #if defined (_MSC_VER)
            return _fseeki64 (f, static_cast<__int64> (offset), SEEK_SET) == 0;
           #else
            return fseeko (f, static_cast<off_t> (offset), SEEK_SET) == 0;
           #endif
        }

        std::uint64_t tellPosition (std::FILE* f) noexcept
        {
           #if defined (_MSC_VER)
            const auto pos = _ftelli64 (f);
           #else
            const auto pos = ftello (f);
           #endif
            return pos < 0 ? 0 : static_cast<std::uint64_t> (pos);
        }
    }

    bool MemoryByteSource::read (std::uint64_t offset, void* dest, std::size_t numBytes) noexcept
    {
        if (offset > bytes.size() || numBytes > bytes.size() - offset)
            return false;

        if (numBytes > 0)
            std::memcpy (dest, bytes.data() + offset, numBytes);

        return true;
    }

    bool FileByteSource::open (const std::filesystem::path& file)
    {
        close();

       #if defined (_WIN32)
        if (_wfopen_s (&handle, file.c_str(), L"rb") != 0)
            handle = nullptr;
       #else
        handle = std::fopen (file.c_str(), "rb");
       #endif

        if (handle == nullptr)
            return false;

        if (! seekTo (handle, 0) || std::fseek (handle, 0, SEEK_END) != 0)
        {
            close();
            return false;
        }

        fileSize = tellPosition (handle);
        return true;
    }

    void FileByteSource::close() noexcept
    {
        if (handle != nullptr)
            std::fclose (handle);

        handle = nullptr;
        fileSize = 0;
    }

    bool FileByteSource::read (std::uint64_t offset, void* dest, std::size_t numBytes) noexcept
    {
        if (handle == nullptr || offset > fileSize || numBytes > fileSize - offset)
            return false;

        if (numBytes == 0)
            return true;

        return seekTo (handle, offset) && std::fread (dest, 1, numBytes, handle) == numBytes;
    }
}
