#include <decatrack/core/session/PresetLibrary.h>
#include <decatrack/core/model/OctaMode.h>

#include <decatrack/core/model/PresetFormat.h>
#include <decatrack/core/model/ProjectFile.h>
#include <decatrack/core/session/PatternEditing.h>
#include <decatrack/core/session/PresetTransfer.h>

#include <algorithm>
#include <system_error>

namespace decatrack::session
{
    namespace
    {
        namespace fs = std::filesystem;

        bool validPlace (int bank, int slot) noexcept
        {
            return bank >= 0 && bank < kPresetBanks && slot >= 0 && slot < kPresetBankSlots;
        }
    }

    PresetLibrary::PresetLibrary (fs::path root) : folder (std::move (root)) {}

    fs::path PresetLibrary::fileOf (LibraryKind kind, int bank, int slot) const
    {
        const bool preset = kind == LibraryKind::Preset;
        auto number = std::to_string (slot + 1);
        number.insert (0, 3 - std::min<std::size_t> (3, number.size()), '0');

        return folder / (preset ? "Presets" : "Kits") / std::string (1, static_cast<char> ('A' + bank))
               / (number + (preset ? ".hxpreset" : ".hxkit"));
    }

    bool PresetLibrary::occupied (LibraryKind kind, int bank, int slot) const
    {
        std::error_code error;
        return validPlace (bank, slot) && fs::is_regular_file (fileOf (kind, bank, slot), error);
    }

    std::optional<model::Preset> PresetLibrary::preset (int bank, int slot) const
    {
        const auto bytes = validPlace (bank, slot) ? model::readProjectBytes (fileOf (LibraryKind::Preset, bank, slot))
                                                   : std::nullopt;
        return bytes ? model::decodePreset (*bytes, folder) : std::nullopt;
    }

    std::optional<model::Kit> PresetLibrary::kit (int bank, int slot) const
    {
        const auto bytes = validPlace (bank, slot) ? model::readProjectBytes (fileOf (LibraryKind::Kit, bank, slot))
                                                   : std::nullopt;
        return bytes ? model::decodeKit (*bytes, folder) : std::nullopt;
    }

    std::vector<LibraryEntry> PresetLibrary::list (LibraryKind kind, int bank) const
    {
        std::vector<LibraryEntry> entries;

        for (int slot = 0; slot < kPresetBankSlots; ++slot)
        {
            if (! occupied (kind, bank, slot))
                continue;

            if (kind == LibraryKind::Preset)
            {
                if (const auto found = preset (bank, slot))
                    entries.push_back ({ slot, found->name, found->tags, found->locked, 1 });
            }
            else if (const auto found = kit (bank, slot))
            {
                const model::TrackSound blank;
                int tracks = 0;

                // Une piste MIDI vierge d'un kit fait en mode Octatrack ne compte pas non plus.
                for (int t = 0; t < kNumTracks; ++t)
                    if ((found->part.track (t) != blank && found->part.track (t) != model::layoutDefaultSound (true, t))
                        || ! found->samples[static_cast<std::size_t> (t)].file.empty())
                        ++tracks;

                entries.push_back ({ slot, found->name, 0, found->locked, tracks });
            }
        }

        return entries;
    }

    bool PresetLibrary::storeSample (std::string& file) const
    {
        if (file.empty())
            return true;

        std::error_code error;
        const auto source = pathFromUtf8 (file);
        const auto samples = folder / "Samples";

        if (! fs::is_regular_file (source, error))
            return false;

        const auto relative = source.lexically_normal().lexically_relative (samples.lexically_normal());

        if (! relative.empty() && *relative.begin() != fs::path (".."))
            return true; // déjà dans la bibliothèque

        fs::create_directories (samples, error);
        const auto stem = utf8FromPath (source.stem()), extension = utf8FromPath (source.extension());

        for (int n = 1; n < 1000; ++n)
        {
            const auto target = samples / (n == 1 ? source.filename()
                                                  : pathFromUtf8 (stem + " (" + std::to_string (n) + ")" + extension));

            if (fs::exists (target, error))
            {
                if (! sameFileContent (utf8FromPath (target), file))
                    continue; // un autre son porte ce nom
            }
            else if (! fs::copy_file (source, target, error) || error)
                return false;

            file = utf8FromPath (target);
            return true;
        }

        return false;
    }

    LibraryStatus PresetLibrary::write (LibraryKind kind, int bank, int slot, const std::vector<std::uint8_t>& bytes) const
    {
        const auto file = fileOf (kind, bank, slot);
        std::error_code error;
        fs::create_directories (file.parent_path(), error);
        return model::writeFileAtomically (file, bytes) ? LibraryStatus::Ok : LibraryStatus::WriteFailed;
    }

    LibraryStatus PresetLibrary::savePreset (int bank, int slot, model::Preset preset)
    {
        if (! validPlace (bank, slot))
            return LibraryStatus::WriteFailed;

        if (const auto before = this->preset (bank, slot); before && before->locked)
            return LibraryStatus::Protected;

        const bool copied = storeSample (preset.sample.file);
        const auto status = write (LibraryKind::Preset, bank, slot, model::encodePreset (preset, folder));
        return status == LibraryStatus::Ok && ! copied ? LibraryStatus::SampleNotCopied : status;
    }

    LibraryStatus PresetLibrary::saveKit (int bank, int slot, model::Kit kit)
    {
        if (! validPlace (bank, slot))
            return LibraryStatus::WriteFailed;

        if (const auto before = this->kit (bank, slot); before && before->locked)
            return LibraryStatus::Protected;

        bool copied = true;

        for (auto& sample : kit.samples)
            copied = storeSample (sample.file) && copied;

        const auto status = write (LibraryKind::Kit, bank, slot, model::encodeKit (kit, folder));
        return status == LibraryStatus::Ok && ! copied ? LibraryStatus::SampleNotCopied : status;
    }

    LibraryStatus PresetLibrary::remove (LibraryKind kind, int bank, int slot)
    {
        if (! occupied (kind, bank, slot))
            return LibraryStatus::Empty;

        const bool locked = kind == LibraryKind::Preset ? preset (bank, slot).value_or (model::Preset {}).locked
                                                        : kit (bank, slot).value_or (model::Kit {}).locked;

        if (locked)
            return LibraryStatus::Protected;

        // Les samples restent dans la bibliothèque : d'autres presets peuvent s'en servir.
        std::error_code error;
        return fs::remove (fileOf (kind, bank, slot), error) ? LibraryStatus::Ok : LibraryStatus::WriteFailed;
    }

    LibraryStatus PresetLibrary::rename (LibraryKind kind, int bank, int slot, const std::string& name)
    {
        if (kind == LibraryKind::Preset)
        {
            auto found = preset (bank, slot);

            if (! found || found->locked)
                return found ? LibraryStatus::Protected : LibraryStatus::Empty;

            found->name = name;
            return write (kind, bank, slot, model::encodePreset (*found, folder));
        }

        auto found = kit (bank, slot);

        if (! found || found->locked)
            return found ? LibraryStatus::Protected : LibraryStatus::Empty;

        found->name = name;
        return write (kind, bank, slot, model::encodeKit (*found, folder));
    }

    LibraryStatus PresetLibrary::setTags (int bank, int slot, std::uint32_t tags)
    {
        auto found = preset (bank, slot);

        if (! found || found->locked)
            return found ? LibraryStatus::Protected : LibraryStatus::Empty;

        found->tags = tags & model::kPresetTagMask;
        return write (LibraryKind::Preset, bank, slot, model::encodePreset (*found, folder));
    }

    LibraryStatus PresetLibrary::setProtected (LibraryKind kind, int bank, int slot, bool locked)
    {
        if (kind == LibraryKind::Preset)
        {
            auto found = preset (bank, slot);

            if (! found)
                return LibraryStatus::Empty;

            found->locked = locked;
            return write (kind, bank, slot, model::encodePreset (*found, folder));
        }

        auto found = kit (bank, slot);

        if (! found)
            return LibraryStatus::Empty;

        found->locked = locked;
        return write (kind, bank, slot, model::encodeKit (*found, folder));
    }

    int PresetLibrary::firstFree (LibraryKind kind, int bank) const
    {
        for (int slot = 0; slot < kPresetBankSlots; ++slot)
            if (! occupied (kind, bank, slot))
                return slot;

        return -1;
    }

    LibraryStatus PresetLibrary::copyToBank (LibraryKind kind, int bank, int slot, int destinationBank)
    {
        const int free = firstFree (kind, destinationBank);

        if (free < 0 || destinationBank < 0 || destinationBank >= kPresetBanks)
            return LibraryStatus::BankFull;

        if (kind == LibraryKind::Preset)
        {
            auto found = preset (bank, slot);

            if (! found)
                return LibraryStatus::Empty;

            found->locked = false;
            return write (kind, destinationBank, free, model::encodePreset (*found, folder));
        }

        auto found = kit (bank, slot);

        if (! found)
            return LibraryStatus::Empty;

        found->locked = false;
        return write (kind, destinationBank, free, model::encodeKit (*found, folder));
    }
}
