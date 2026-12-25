#include "ProjectFormat.h"

#include <decatrack/core/model/ProjectFile.h>
#include <decatrack/core/session/PatternEditing.h>

#include <fstream>
#include <system_error>
#include <utility>

namespace decatrack::model
{
    namespace
    {
        using serial::ByteReader;
        using serial::ByteWriter;

        constexpr std::uint8_t kUnsavedFlag = 1;

        // Chemin de file relatif à folder s'il est dedans, sinon vide. Séparateurs « / » (UTF-8).
        std::string relativeInside (const std::string& file, const std::filesystem::path& folder)
        {
            const auto path = session::pathFromUtf8 (file).lexically_normal();
            const auto relative = path.lexically_relative (folder.lexically_normal());

            if (relative.empty() || *relative.begin() == std::filesystem::path ("..")
                || relative == std::filesystem::path ("."))
                return {};

            const auto u8 = relative.generic_u8string();
            return { reinterpret_cast<const char*> (u8.data()), u8.size() };
        }

        void writeRelativeList (ByteWriter& w, std::uint8_t list, const auto& files, const std::filesystem::path& folder)
        {
            for (std::size_t slot = 0; slot < files.size(); ++slot)
            {
                if (files[slot].empty())
                    continue;

                const auto relative = relativeInside (files[slot], folder);

                if (relative.empty())
                    continue;

                const auto marker = w.beginChunk (format::kRelativeSample);
                w.u8 (list);
                w.u16 (static_cast<std::uint16_t> (slot));
                w.string (relative);
                w.endChunk (marker);
            }
        }

        // Le sample du slot est à relative dans folder : son chemin devient celui-là, réglages gardés.
        void useRelativeSample (Project& project, MachineType machine, int slot, const std::string& relative,
                                const std::filesystem::path& folder)
        {
            const bool flex = machine == MachineType::Flex;

            if (flex ? ! isValidFlexSlot (slot) : ! isValidStaticSlot (slot))
                return;

            const auto& current = flex ? project.flexSample (slot) : project.staticSample (slot);
            const auto part = session::pathFromUtf8 (relative);

            if (current.empty() || part.empty() || part.has_root_path())
                return;

            std::error_code error;
            auto candidate = (folder / part).lexically_normal();

            if (! std::filesystem::is_regular_file (candidate, error))
                return;

            const auto setup = project.sampleSetup (machine, slot);
            const auto file = session::utf8FromPath (candidate.make_preferred());

            if (flex)
                project.setFlexSample (slot, file);
            else
                project.setStaticSample (slot, file);

            project.setSampleSetup (machine, slot, setup);
        }

        // Idem pour le sample d'un preset de la réserve.
        void useRelativePoolSample (Project& project, std::size_t index, const std::string& relative,
                                    const std::filesystem::path& folder)
        {
            const auto part = session::pathFromUtf8 (relative);

            if (index >= project.pool->size() || part.empty() || part.has_root_path())
                return;

            std::error_code error;
            auto candidate = (folder / part).lexically_normal();

            if (std::filesystem::is_regular_file (candidate, error))
                project.pool.edit()[index].sample.file = session::utf8FromPath (candidate.make_preferred());
        }

        // Parcourt les chunks de premier niveau (après la signature et la version).
        template <typename Fn>
        void forEachChunk (std::span<const std::uint8_t> bytes, Fn&& fn)
        {
            ByteReader r (bytes);
            std::uint32_t magic = 0, version = 0, tag = 0;
            ByteReader body;

            if (! r.u32 (magic) || ! r.u32 (version))
                return;

            while (r.nextChunk (tag, body))
                fn (tag, body);
        }
    }

    std::vector<std::uint8_t> encodeProject (const Project& project, const std::filesystem::path& folder)
    {
        auto bytes = saveProject (project);

        if (! folder.empty())
        {
            ByteWriter w (bytes);
            writeRelativeList (w, format::kFlexList, project.samples->flex, folder);
            writeRelativeList (w, format::kStaticList, project.samples->statics, folder);

            for (std::size_t i = 0; i < project.pool->size(); ++i) // samples de la réserve
            {
                const auto& file = (*project.pool)[i].sample.file;
                const auto relative = file.empty() ? std::string() : relativeInside (file, folder);

                if (relative.empty())
                    continue;

                const auto marker = w.beginChunk (format::kPoolSample);
                w.u16 (static_cast<std::uint16_t> (i));
                w.string (relative);
                w.endChunk (marker);
            }
        }

        return bytes;
    }

    LoadResult decodeProject (std::span<const std::uint8_t> bytes, const std::filesystem::path& folder)
    {
        auto result = loadProject (bytes);

        if (! result.ok() || folder.empty())
            return result;

        forEachChunk (bytes, [&] (std::uint32_t tag, ByteReader& body)
        {
            std::uint8_t list = 0;
            std::uint16_t slot = 0;
            std::string relative;

            if (tag == format::kPoolSample && body.u16 (slot) && body.string (relative, format::kMaxSamplePathBytes))
            {
                useRelativePoolSample (result.project, slot, relative, folder);
                return;
            }

            if (tag != format::kRelativeSample || ! body.u8 (list) || ! body.u16 (slot)
                || ! body.string (relative, format::kMaxSamplePathBytes))
                return;

            if (list == format::kFlexList || list == format::kStaticList)
                useRelativeSample (result.project, list == format::kFlexList ? MachineType::Flex : MachineType::Static,
                                   slot, relative, folder);
        });

        return result;
    }

    std::vector<std::uint8_t> encodeState (const Project& project, const ProjectLink& link)
    {
        const auto folder = link.file.empty() ? std::filesystem::path() : session::pathFromUtf8 (link.file).parent_path();
        auto bytes = encodeProject (project, folder);

        if (! link.file.empty() || ! link.unsaved)
        {
            ByteWriter w (bytes);
            const auto marker = w.beginChunk (format::kProjectLink);
            w.u8 (link.unsaved ? kUnsavedFlag : 0);
            w.string (link.file);
            w.endChunk (marker);
        }

        return bytes;
    }

    StateResult decodeState (std::span<const std::uint8_t> bytes)
    {
        StateResult state;

        forEachChunk (bytes, [&] (std::uint32_t tag, ByteReader& body)
        {
            std::uint8_t flags = 0;
            std::string file;

            if (tag == format::kProjectLink && body.u8 (flags) && body.string (file, format::kMaxSamplePathBytes))
                state.link = { std::move (file), (flags & kUnsavedFlag) != 0 };
        });

        const auto folder = state.link.file.empty() ? std::filesystem::path()
                                                    : session::pathFromUtf8 (state.link.file).parent_path();
        state.result = decodeProject (bytes, folder);
        return state;
    }

    bool writeFileAtomically (const std::filesystem::path& file, std::span<const std::uint8_t> bytes)
    {
        auto temporary = file;
        temporary += ".tmp";
        std::error_code error;

        {
            std::ofstream out (temporary, std::ios::binary | std::ios::trunc);
            out.write (reinterpret_cast<const char*> (bytes.data()), static_cast<std::streamsize> (bytes.size()));
            out.close();

            if (out.fail())
            {
                std::filesystem::remove (temporary, error);
                return false;
            }
        }

        std::filesystem::rename (temporary, file, error);

        if (error)
        {
            std::error_code ignored;
            std::filesystem::remove (temporary, ignored);
            return false;
        }

        return true;
    }

    std::optional<std::vector<std::uint8_t>> readProjectBytes (const std::filesystem::path& file)
    {
        std::error_code error;

        if (! std::filesystem::is_regular_file (file, error))
            return std::nullopt;

        const auto size = std::filesystem::file_size (file, error);

        if (error || size > kMaxProjectFileBytes)
            return std::nullopt;

        std::vector<std::uint8_t> bytes (static_cast<std::size_t> (size));
        std::ifstream in (file, std::ios::binary);
        in.read (reinterpret_cast<char*> (bytes.data()), static_cast<std::streamsize> (bytes.size()));

        if (! in)
            return std::nullopt;

        return bytes;
    }
}
