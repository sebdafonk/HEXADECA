// Conteneur REX2 : des blocs (nom sur 4 lettres, taille gros-boutiste, contenu, octet de bourrage si la
// taille est impaire) ; « CAT  » contient d'autres blocs. Lus : HEAD (signature), GLOB (mesures,
// sensibilité), SINF (format audio, bornes de la boucle), SLCE (un par repère), SDAT (audio).

#include <decatrack/core/external/RexFile.h>
#include <decatrack/core/external/RexDwop.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace decatrack::external
{
    namespace
    {
        constexpr std::size_t kMaxMarkers = 4096;
        constexpr std::uint32_t kMaxFrames = 10u * 60u * 192000u;

        std::uint32_t be16 (const std::uint8_t* p) noexcept { return (std::uint32_t { p[0] } << 8) | p[1]; }
        std::uint32_t be32 (const std::uint8_t* p) noexcept { return (be16 (p) << 16) | be16 (p + 2); }

        struct Marker
        {
            std::uint32_t start = 0, length = 0, level = 0;
            std::uint8_t flags = 0; // 1 coupée, 2 verrouillée, 4 choisie
        };

        struct Chunks
        {
            bool head = false;
            const std::uint8_t* glob = nullptr;
            const std::uint8_t* sinf = nullptr;
            std::span<const std::uint8_t> audio;
            std::vector<Marker> markers;
        };

        bool walk (std::span<const std::uint8_t> bytes, int depth, Chunks& out)
        {
            std::size_t position = 0;

            while (position + 8 <= bytes.size())
            {
                const auto* header = bytes.data() + position;
                const std::size_t size = be32 (header + 4);
                const auto is = [header] (const char* name) { return std::memcmp (header, name, 4) == 0; };

                if (size > bytes.size() - position - 8)
                    return false;

                const auto body = bytes.subspan (position + 8, size);
                const auto* data = body.data();

                if (is ("CAT ") && size >= 4)
                {
                    if (depth >= 4 || ! walk (body.subspan (4), depth + 1, out))
                        return false;
                }
                else if (is ("HEAD") && size >= 6)
                    out.head = be32 (data) == 0x490cf18du && data[4] == 0xbc && data[5] <= 3;
                else if (is ("GLOB") && size >= 22)
                    out.glob = data;
                else if (is ("SINF") && size >= 18)
                    out.sinf = data;
                else if (is ("SDAT"))
                    out.audio = body;
                else if (is ("SLCE") && size >= 10 && out.markers.size() < kMaxMarkers)
                    out.markers.push_back ({ be32 (data), be32 (data + 4), be16 (data + 8),
                                             size > 10 ? data[10] : std::uint8_t { 0 } });

                position += 8 + size + (size & 1);
            }

            return true;
        }

        // Un repère devient une slice s'il a une longueur, un état, ou s'il dépasse le seuil réglé par la
        // sensibilité (0..99) du fichier.
        bool visible (const Marker& marker, int sensitivity) noexcept
        {
            const auto range = (static_cast<std::uint32_t> (std::min (sensitivity, 99)) * 0x7fffu + 98u) / 99u;
            return marker.length > 1 || (marker.flags & 7) != 0 || marker.level > 0x7fffu - range;
        }

        bool fail (std::string& error, const char* text)
        {
            error = text;
            return false;
        }
    }

    bool decodeRex (std::span<const std::uint8_t> bytes, RexLoop& out, std::string& error)
    {
        out = {};

        if (bytes.size() < 12 || std::memcmp (bytes.data(), "CAT ", 4) != 0)
            return fail (error, "Not a REX2 file");

        Chunks chunks;

        if (! walk (bytes, 0, chunks) || ! chunks.head || chunks.glob == nullptr || chunks.sinf == nullptr
            || chunks.audio.empty())
            return fail (error, "Damaged or unsupported REX2 file");

        const auto* sinf = chunks.sinf;
        const int channels = sinf[0];
        const int bitDepth = sinf[1] == 3 ? 16 : sinf[1] == 5 ? 24 : 0;
        const auto sampleRate = be32 (sinf + 2);
        const auto total = be32 (sinf + 6);
        auto loopStart = be32 (sinf + 10);
        auto loopEnd = be32 (sinf + 14);

        if ((channels != 1 && channels != 2) || bitDepth == 0 || sampleRate < 8000 || sampleRate > 192000
            || total == 0 || total > kMaxFrames)
            return fail (error, "Unsupported REX2 audio format");

        if (loopEnd <= loopStart || loopEnd > total)
        {
            loopStart = 0;
            loopEnd = total;
        }

        const auto* glob = chunks.glob;
        const int bars = static_cast<int> (be16 (glob + 4));
        const int beats = glob[6], numerator = glob[7] > 0 ? glob[7] : 4, sensitivity = glob[9];
        const int quarters = bars * numerator + beats;

        std::vector<std::int32_t> pcm;

        if (! decodeDwop (chunks.audio, channels, bitDepth, total, pcm))
            return fail (error, "Cannot decode the REX2 audio");

        out.channels = channels;
        out.sampleRate = static_cast<int> (sampleRate);
        out.bitDepth = bitDepth;
        out.quarters = quarters > 0 ? quarters : 4;
        out.fileTempo = be32 (glob + 16) / 1000.0;
        out.pcm.assign (pcm.begin() + static_cast<std::ptrdiff_t> (std::size_t { loopStart } * static_cast<std::size_t> (channels)),
                        pcm.begin() + static_cast<std::ptrdiff_t> (std::size_t { loopEnd } * static_cast<std::size_t> (channels)));

        std::sort (chunks.markers.begin(), chunks.markers.end(),
                   [] (const Marker& a, const Marker& b) { return a.start < b.start; });

        for (const auto& marker : chunks.markers)
        {
            if (marker.start < loopStart || marker.start >= loopEnd || ! visible (marker, sensitivity))
                continue;

            const std::int64_t start = marker.start - loopStart;

            if (out.slices.empty() || start > out.slices.back().start)
                out.slices.push_back ({ start, (marker.flags & 1) != 0 });
        }

        // Le début de la boucle est une slice même sans repère.
        if (out.slices.empty() || out.slices.front().start > 0)
            out.slices.insert (out.slices.begin(), { 0, false });

        return true;
    }
}
