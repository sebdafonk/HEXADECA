#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <span>

namespace decatrack::sample
{
    // Accès aléatoire en lecture à des octets : un fichier (lecture par blocs, sans tout charger)
    // ou un tampon en mémoire (tests, banc de rendu). Hors thread audio.
    class ByteSource
    {
    public:
        virtual ~ByteSource() = default;

        virtual std::uint64_t size() const noexcept = 0;

        // Copie exactement numBytes octets à partir de offset. false si hors limites ou erreur.
        virtual bool read (std::uint64_t offset, void* dest, std::size_t numBytes) noexcept = 0;
    };

    // Vue sur des octets en mémoire (non propriétaire).
    class MemoryByteSource final : public ByteSource
    {
    public:
        explicit MemoryByteSource (std::span<const std::uint8_t> bytesToRead) noexcept : bytes (bytesToRead) {}

        std::uint64_t size() const noexcept override { return bytes.size(); }
        bool read (std::uint64_t offset, void* dest, std::size_t numBytes) noexcept override;

    private:
        std::span<const std::uint8_t> bytes;
    };

    // Fichier ouvert en lecture binaire (chemins Unicode compris sous Windows). Non copiable.
    // Un seul thread à la fois (la position de lecture est partagée).
    class FileByteSource final : public ByteSource
    {
    public:
        FileByteSource() = default;
        explicit FileByteSource (const std::filesystem::path& file) { open (file); }
        ~FileByteSource() override { close(); }

        FileByteSource (const FileByteSource&) = delete;
        FileByteSource& operator= (const FileByteSource&) = delete;

        bool open (const std::filesystem::path& file);
        void close() noexcept;
        bool isOpen() const noexcept { return handle != nullptr; }

        std::uint64_t size() const noexcept override { return fileSize; }
        bool read (std::uint64_t offset, void* dest, std::size_t numBytes) noexcept override;

    private:
        std::FILE* handle = nullptr;
        std::uint64_t fileSize = 0;
    };
}
