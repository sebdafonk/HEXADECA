#include "ExportContext.h"
#include "ImportTone.h"

#include <algorithm>
#include <cstring>
#include <initializer_list>

// Fichiers d'un projet neuf de la machine, reconstitués octet par octet d'après les banks jamais
// utilisées du dossier PRESETS de l'utilisateur (OS 1.30D) et d'un projet 1.40A : voir
// docs/decisions/mode-octatrack.md. Aucun contenu d'origine n'est embarqué : seulement les valeurs
// par défaut des réglages.
namespace decatrack::external
{
    namespace
    {
        void put (std::uint8_t* at, std::initializer_list<std::uint8_t> bytes) noexcept
        {
            std::copy (bytes.begin(), bytes.end(), at);
        }

        void putTag (std::uint8_t* at, const char* tag) noexcept
        {
            std::memcpy (at, tag, std::strlen (tag));
        }

        Bytes withHeader (std::size_t size, const char* type, std::uint8_t version)
        {
            Bytes out (size, 0);
            putTag (out.data(), "FORM");
            putTag (out.data() + 8, type);
            out[kHeaderBytes - 1] = version;
            return out;
        }

        void blankAudioTrack (std::uint8_t* b, int track)
        {
            putTag (b, "TRAC");
            b[kTrackIndex] = static_cast<std::uint8_t> (track);
            std::fill_n (b + kSwingMask, 8, std::uint8_t { 0xaa }); // pas pairs
            put (b + kTrackLength, { 0x10, 0x02, 0x00, 0xff });
            std::fill_n (b + kLockTable, 64 * kLockBytes, kNoLock);
        }

        void blankMidiTrack (std::uint8_t* b, int track)
        {
            putTag (b, "MTRA");
            b[kTrackIndex] = static_cast<std::uint8_t> (track);
            std::fill_n (b + kMidiSwingMask, 8, std::uint8_t { 0xaa });
            put (b + kMidiTrackLength, { 0x10, 0x02, 0x00, 0xff });
            std::fill_n (b + kMidiLockTable, 64 * kLockBytes, kNoLock);
        }

        void blankPattern (std::uint8_t* b, bool os140)
        {
            putTag (b, "PTRN");

            for (int t = 0; t < kSetTracks; ++t)
            {
                blankAudioTrack (b + kPatternHeaderBytes + static_cast<std::size_t> (t) * kSetTrackBytes, t);
                blankMidiTrack (b + kPatternHeaderBytes + kSetTracks * kSetTrackBytes
                                    + static_cast<std::size_t> (t) * kSetMidiTrackBytes, t);
            }

            auto* settings = b + kSettingsOffset;
            put (settings, { 0x00, 0x10, 0x02, 0x10, 0x02, 0x00, 0x00, 0x00 }); // M.LEN, M.SCALE, LEN, SCALE...

            if (os140)
                put (settings + kSettingsBytes130, { 0x00, 0x00, 0x0b, 0x40 }); // tempo x 24 : 120
        }

        void blankPart (std::uint8_t* b, int index, bool os140)
        {
            putTag (b, "PART");
            b[kPartIndexByte] = static_cast<std::uint8_t> (index);
            std::fill_n (b + kFx1Types, kSetTracks, kFilterType);
            std::fill_n (b + kFx2Types, kSetTracks, kDelayType);
            b[kSideScenes + 1] = 8; // scènes 1 et 9
            std::fill_n (b + kPartLevels, 2 * kSetTracks, kDefaultLevel);

            const auto filter = fxDefaults (kFilterType), delay = fxDefaults (kDelayType);

            for (int t = 0; t < kSetTracks; ++t)
            {
                const auto i = static_cast<std::size_t> (t);

                auto* playback = b + kPlayback + i * kPlaybackStride;
                put (playback, { 0x40, 0, 0, 0x7f, 0, 0x4f, 0x40, 0, 0, 0x7f, 0, 0x4f }); // Static, Flex
                put (playback + 12, { 0, 0x40, 0, 0, 0x40, 0 });                         // Thru
                put (playback + 24, { 0x40, 0x02, 0x01, 0x7f, 0x40, 0x01 });             // Pickup

                auto* params = b + kPartParams + i * kPartParamsStride;
                put (params, { 0x20, 0x20, 0x20, 0, 0, 0, 0, 0x7f, 0x7f, 0x40, 0x40, 0x7f });
                std::copy (filter.main.begin(), filter.main.end(), params + 12);
                std::copy (delay.main.begin(), delay.main.end(), params + 18);

                auto* setup = b + kPlaybackSetup + i * kPlaybackStride;
                put (setup, { 0x01, 0, 0, 0, 0x01, 0x40, 0x01, 0, 0, 0, 0x01, 0x40 });
                put (setup + 28, { 0x01, 0x40 });

                auto* slots = b + kSlots + i * kSlotsStride;
                slots[0] = slots[1] = static_cast<std::uint8_t> (t);
                slots[4] = static_cast<std::uint8_t> (kSetSlots + t);

                auto* pages = b + kTrackSetups + i * kTrackSetupsStride;
                put (pages + 6, { 0x01, 0x01 }); // AMP SETUP
                std::copy (filter.setup.begin(), filter.setup.end(), pages + kSetupFx);
                std::copy (delay.setup.begin(), delay.setup.end(), pages + kSetupFx + 6);

                put (b + kMidiParams + i * kMidiParamsStride,
                     { 0x30, 0x64, 0x06, 0x40, 0x40, 0x40, 0x20, 0x20, 0x20, 0, 0, 0,
                       0x40, 0, 0, 0x05, 0, 0x06, 0x40, 0, 0x7f, 0, 0, 0x40 });

                auto* midi = b + kMidiSetups + i * kMidiSetupsStride;
                put (midi, { 0, 0x80, 0x80, 0, static_cast<std::uint8_t> (os140 ? 0x80 : 0) });
                midi[14] = 0x07; // longueur de l'arpégiateur - 1
                put (midi + 20, { 0x07, 0x01, 0x02, 0x0a, 0x47, 0x48, 0x49, 0x4a, 0x4b, 0x4c }); // numéros de CC

                put (b + kRecorderSetups + i * kRecorderStride,
                     { 0x01, 0x01, 0x40, static_cast<std::uint8_t> (os140 ? 1 : 0), 0, 0x01, 0, 0, 0, 0xff, 0xff, 0 });
            }

            std::fill_n (b + kPartScenes, kSetScenes * kSetTracks * kLockBytes, kNoLock);
            std::fill_n (b + kPartScenes + kSetScenes * kSetTracks * kLockBytes, kSetScenes * 10, kNoLock);
            std::fill_n (b + kMidiArpMasks, 2 * kSetTracks, kNoLock); // tous les pas actifs
        }
    }

    FxBytes fxDefaults (std::uint8_t code) noexcept
    {
        // Valeurs les plus fréquentes de chaque effet dans les projets de l'utilisateur.
        switch (code)
        {
            case kSpatialType: return { { 0x7f, 0, 0x60, 0, 0x7f, 0 }, { 0, 0x03, 0x7f, 0, 0x40, 0x40 } };
            case kFilterType:  return { { 0, 0x7f, 0, 0x40, 0, 0x40 }, { 0, 0, 0x01, 0, 0x03, 0 } };
            case kDelayType:   return { { 0x2f, 0, 0x7f, 0, 0x7f, 0 }, { 0, 0x01, 0x7f, 0x01, 0, 0 } };
            case kEqType:      return { { 0x22, 0x40, 0, 0x40, 0x40, 0 }, { 0x01, 0, 0, 0x01, 0, 0 } };
            case kDjEqType:    return { { 0x40, 0, 0x40, 0x40, 0x40, 0x40 }, {} };
            case kPhaserType:  return { { 0x40, 0x40, 0x20, 0x40, 0x5a, 0 }, { 0, 0x02, 0, 0, 0, 0 } };
            case kFlangerType: return { { 0x40, 0x40, 0x20, 0x2d, 0, 0 }, {} };
            case kChorusType:  return { { 0x40, 0x40, 0x0d, 0, 0x7f, 0 }, { 0x02, 0, 0, 0x7f, 0, 0 } };
            case kCombType:    return { { 0x1a, 0x40, 0x7f, 0x60, 0x7f, 0 }, {} };
            case kCompType:    return { { 0x2d, 0x37, 0x40, 0x69, 0x11, 0x4e }, { 0x7f, 0x01, 0x7f, 0, 0, 0 } };
            case kPlateType:   return { { 0x18, 0, 0x7f, 0, 0x7f, 0 }, {} };
            case kDarkType:    return { { 0x18, 0, 0x7f, 0, 0x7f, 0 }, { 0, 0x40, 0, 0, 0, 0 } };
            default:           return { {}, {} }; // NONE, LO-FI
        }
    }

    void writeChecksum (Bytes& file) noexcept
    {
        unsigned sum = 0;

        for (std::size_t i = kChecksumFrom; i + kChecksumBytes < file.size(); ++i)
            sum += file[i];

        file[file.size() - 2] = static_cast<std::uint8_t> (sum >> 8);
        file[file.size() - 1] = static_cast<std::uint8_t> (sum);
    }

    Bytes blankBank (bool os140)
    {
        const std::size_t patternBytes = kSettingsOffset + (os140 ? kSettingsBytes140 : kSettingsBytes130);
        const std::size_t parts = kHeaderBytes + kSetPatterns * patternBytes;
        const std::size_t tail = parts + kPartCount * kSetPartBytes;
        const std::size_t names = tail + kBankPartFlags;
        auto out = withHeader (names + kSetParts * kPartNameBytes + kChecksumBytes, "DPS1BANK",
                               static_cast<std::uint8_t> (os140 ? 23 : 22));

        for (int p = 0; p < kSetPatterns; ++p)
            blankPattern (out.data() + kHeaderBytes + static_cast<std::size_t> (p) * patternBytes, os140);

        for (int p = 0; p < static_cast<int> (kPartCount); ++p)
            blankPart (out.data() + parts + static_cast<std::size_t> (p) * kSetPartBytes, p % kSetParts, os140);

        constexpr const char* kNames[kSetParts] = { "ONE", "TWO", "THREE", "FOUR" };

        for (int p = 0; p < kSetParts; ++p)
            putTag (out.data() + names + static_cast<std::size_t> (p) * kPartNameBytes, kNames[p]);

        writeChecksum (out);
        return out;
    }

    Bytes blankMarkers()
    {
        auto out = withHeader (kMarkersBytes, "DPS1SAMP", 4);
        writeChecksum (out);
        return out;
    }

    Bytes blankArrangement()
    {
        auto out = withHeader (kArrangementBytes, "DPS1ARRA", 6);
        writeChecksum (out);
        return out;
    }
}
