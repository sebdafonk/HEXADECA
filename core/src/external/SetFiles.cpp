#include <decatrack/core/external/SetFiles.h>

#include <algorithm>
#include <charconv>
#include <cstring>

namespace decatrack::external
{
    namespace
    {
        constexpr std::size_t kHeaderBytes = 22;        // en-tête d'un bank ou d'un markers
        constexpr std::size_t kPatternHeaderBytes = 8;  // « PTRN » + 4
        constexpr std::size_t kPartCount = 8;           // 4 en cours + 4 sauvegardées
        constexpr std::size_t kChecksumBytes = 2;
        constexpr std::size_t kMarkerBytes = 784;       // un slot : trim, boucle, 64 slices, nombre
        constexpr std::size_t kMarkerEntries = 264;     // 136 Flex (dont 8 enregistreurs) + 128 Static

        // Réglages en fin de pattern : après les 8 pistes audio et les 8 pistes MIDI.
        constexpr std::size_t kSettingsOffset = kPatternHeaderBytes + kSetTracks * (kSetTrackBytes + kSetMidiTrackBytes);

        bool hasTag (std::span<const std::uint8_t> data, std::size_t offset, const char* tag) noexcept
        {
            const std::size_t n = std::strlen (tag);
            return offset + n <= data.size() && std::memcmp (data.data() + offset, tag, n) == 0;
        }

        // Nombre au début de text ; fallback si vide ou illisible.
        int toInt (std::string_view text, int fallback) noexcept
        {
            int value = 0;
            const auto result = std::from_chars (text.data(), text.data() + text.size(), value);
            return result.ec == std::errc {} ? value : fallback;
        }

        // Le texte est en Latin-1 (chemins avec accents) : on le rend en UTF-8.
        std::string latin1ToUtf8 (std::string_view text)
        {
            std::string out;
            out.reserve (text.size());

            for (const char c : text)
            {
                const auto byte = static_cast<unsigned char> (c);

                if (byte < 0x80)
                    out += c;
                else
                {
                    out += static_cast<char> (0xc0 | (byte >> 6));
                    out += static_cast<char> (0x80 | (byte & 0x3f));
                }
            }

            return out;
        }

        void applySampleField (SetSample& s, std::string_view key, std::string_view value)
        {
            if (key == "TYPE")                  s.isStatic = value == "STATIC";
            else if (key == "SLOT")             s.slot = toInt (value, 0);
            else if (key == "PATH")             s.path = latin1ToUtf8 (value);
            else if (key == "BPMx24")           s.tempoTimes24 = toInt (value, 0);
            else if (key == "TRIM_BARSx100")    s.trimBarsTimes100 = toInt (value, 0);
            else if (key == "TSMODE")           s.timeStretch = toInt (value, 0);
            else if (key == "LOOPMODE")         s.loopMode = toInt (value, 0);
            else if (key == "GAIN")             s.gain = toInt (value, 48);
        }
    }

    std::optional<SetText> parseSetText (std::string_view text)
    {
        SetText result;
        SetSample sample;
        bool inSample = false, hasMeta = false, hasTempo = false;

        for (std::size_t start = 0; start < text.size();)
        {
            auto end = text.find ('\n', start);

            if (end == std::string_view::npos)
                end = text.size();

            auto line = text.substr (start, end - start);
            start = end + 1;

            if (! line.empty() && line.back() == '\r')
                line.remove_suffix (1);

            if (line == "[META]")
                hasMeta = true;
            else if (line == "[SAMPLE]")
            {
                sample = {};
                inSample = true;
            }
            else if (line == "[/SAMPLE]")
            {
                if (inSample && sample.slot >= 1 && sample.slot <= kSetSlots && ! sample.path.empty())
                    result.samples.push_back (sample);
                else if (inSample && ! sample.isStatic && sample.slot > kSetSlots && sample.slot <= kSetSlots + kSetTracks)
                    result.recorderGain[static_cast<std::size_t> (sample.slot - kSetSlots - 1)] = sample.gain;

                inSample = false;
            }

            const auto equals = line.find ('=');

            if (equals == std::string_view::npos)
                continue;

            const auto key = line.substr (0, equals);
            const auto value = line.substr (equals + 1);

            if (inSample)
                applySampleField (sample, key, value);
            else if (key == "TEMPOx24")
            {
                result.tempo = toInt (value, 2880) / 24.0;
                hasTempo = true;
            }
            else if (key == "PATTERN_TEMPO_ENABLED")
                result.patternTempo = toInt (value, 0) != 0;
            else if (key == "MASTER_TRACK")
                result.masterTrack = toInt (value, 0) != 0;
            else if (key == "GAIN_AB")
                result.mixer.gainAB = std::clamp (toInt (value, 64), 0, 127);
            else if (key == "GAIN_CD")
                result.mixer.gainCD = std::clamp (toInt (value, 64), 0, 127);
            else if (key == "DIR_AB")
                result.mixer.dirAB = std::clamp (toInt (value, 0), 0, 127);
            else if (key == "DIR_CD")
                result.mixer.dirCD = std::clamp (toInt (value, 0), 0, 127);
            else if (key == "MAIN_LEVEL")
                result.mixer.main = std::clamp (toInt (value, 64), 0, 127);
            else if (key == "CUE_LEVEL")
                result.mixer.cue = std::clamp (toInt (value, 64), 0, 127);
            else if (key == "BANK")
                result.bank = std::clamp (toInt (value, 0), 0, kSetBanks - 1);
            else if (key == "PATTERN")
                result.pattern = std::clamp (toInt (value, 0), 0, kSetPatterns - 1);
        }

        if (! hasMeta || ! hasTempo)
            return std::nullopt;

        return result;
    }

    std::optional<SetBank> SetBank::parse (std::vector<std::uint8_t> bytes)
    {
        SetBank bank;
        bank.data = std::move (bytes);
        const std::span<const std::uint8_t> data (bank.data);

        if (! hasTag (data, 0, "FORM") || ! hasTag (data, 8, "DPS1BANK"))
            return std::nullopt;

        // Les deux formats ne diffèrent que par la fin des patterns : 12 octets (1.40) ou 8 (1.30).
        for (const std::size_t tail : { std::size_t { 12 }, std::size_t { 8 } })
        {
            const std::size_t patternBytes = kSettingsOffset + tail;
            const std::size_t parts = kHeaderBytes + kSetPatterns * patternBytes;

            if (data.size() < parts + kPartCount * kSetPartBytes + kChecksumBytes || ! hasTag (data, parts, "PART"))
                continue;

            for (int p = 0; p < kSetPatterns; ++p)
            {
                const std::size_t offset = kHeaderBytes + static_cast<std::size_t> (p) * patternBytes;

                if (! hasTag (data, offset, "PTRN"))
                    return std::nullopt;

                for (int t = 0; t < kSetTracks; ++t)
                    if (! hasTag (data, offset + kPatternHeaderBytes + static_cast<std::size_t> (t) * kSetTrackBytes, "TRAC"))
                        return std::nullopt;
            }

            bank.patternBytes = patternBytes;
            bank.partsOffset = parts;
            return bank;
        }

        return std::nullopt;
    }

    std::span<const std::uint8_t> SetBank::track (int pattern, int trackIndex) const
    {
        const std::size_t offset = kHeaderBytes + static_cast<std::size_t> (pattern) * patternBytes
                                 + kPatternHeaderBytes + static_cast<std::size_t> (trackIndex) * kSetTrackBytes;
        return std::span<const std::uint8_t> (data).subspan (offset, kSetTrackBytes);
    }

    std::span<const std::uint8_t> SetBank::midiTrack (int pattern, int trackIndex) const
    {
        const std::size_t offset = kHeaderBytes + static_cast<std::size_t> (pattern) * patternBytes + kPatternHeaderBytes
                                 + kSetTracks * kSetTrackBytes + static_cast<std::size_t> (trackIndex) * kSetMidiTrackBytes;
        return std::span<const std::uint8_t> (data).subspan (offset, kSetMidiTrackBytes);
    }

    SetPatternSettings SetBank::settings (int pattern) const
    {
        const auto* s = data.data() + kHeaderBytes + static_cast<std::size_t> (pattern) * patternBytes + kSettingsOffset;

        SetPatternSettings result;
        const int master = (s[0] << 8) | s[1]; // 16 bits ; 0xFFFF : INF
        result.masterInfinite = master == 0xffff;
        result.masterLength = result.masterInfinite ? 16 : std::min (master, 255);
        result.chainByte = s[6];
        result.masterScale = s[2];
        result.length = s[3];
        result.scale = s[4];
        result.perTrack = s[5] != 0;
        result.part = s[7] < kSetParts ? s[7] : 0;

        if (patternBytes == kSettingsOffset + 12)
            result.tempo = ((s[10] << 8) | s[11]) / 24.0;

        return result;
    }

    std::span<const std::uint8_t> SetBank::part (int index) const
    {
        return std::span<const std::uint8_t> (data).subspan (partsOffset + static_cast<std::size_t> (index) * kSetPartBytes,
                                                             kSetPartBytes);
    }

    namespace
    {
        std::uint32_t big32 (const std::uint8_t* p) noexcept
        {
            return (static_cast<std::uint32_t> (p[0]) << 24) | (static_cast<std::uint32_t> (p[1]) << 16)
                   | (static_cast<std::uint32_t> (p[2]) << 8) | p[3];
        }
    }

    bool parseMarker (std::span<const std::uint8_t> markers, bool isStatic, int slot, SetMarker& out)
    {
        if (markers.size() != kHeaderBytes + kMarkerEntries * kMarkerBytes + kChecksumBytes || ! hasTag (markers, 8, "DPS1SAMP")
            || slot < 0 || slot >= kSetSlots)
            return false;

        constexpr std::size_t kFlexEntries = kMarkerEntries - static_cast<std::size_t> (kSetSlots); // 136 : avec les enregistreurs
        const auto* entry = markers.data() + kHeaderBytes + (isStatic ? kFlexEntries : 0) * kMarkerBytes
                            + static_cast<std::size_t> (slot) * kMarkerBytes;
        out = {};
        out.trimStart = big32 (entry);
        out.trimEnd = big32 (entry + 4);
        out.loop = big32 (entry + 8);

        const auto count = std::min<std::uint32_t> (big32 (entry + kMarkerBytes - 4), 64);

        for (std::uint32_t i = 0; i < count; ++i)
        {
            const auto* s = entry + 12 + i * 12;
            out.slices.push_back ({ big32 (s), big32 (s + 4), big32 (s + 8) });
        }

        return true;
    }

    int countSlicedSamples (std::span<const std::uint8_t> markers) noexcept
    {
        if (markers.size() != kHeaderBytes + kMarkerEntries * kMarkerBytes + kChecksumBytes || ! hasTag (markers, 8, "DPS1SAMP"))
            return 0;

        int count = 0;

        for (std::size_t i = 0; i < kMarkerEntries; ++i)
        {
            const auto* slices = markers.data() + kHeaderBytes + i * kMarkerBytes + kMarkerBytes - 4;

            if ((slices[0] | slices[1] | slices[2] | slices[3]) != 0)
                ++count;
        }

        return count;
    }

    std::uint64_t readStepMask (std::span<const std::uint8_t> block, std::size_t offset) noexcept
    {
        std::uint64_t mask = 0;

        for (std::size_t i = 0; i < 8 && offset + i < block.size(); ++i) // gros-boutiste
            mask = (mask << 8) | block[offset + i];

        return mask;
    }
}
