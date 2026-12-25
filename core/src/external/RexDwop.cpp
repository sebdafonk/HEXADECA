// Adapté du décodeur DWOP de VelociLoops (https://github.com/kunitoki/VelociLoops, commit f77609e),
// publié dans le domaine public (The Unlicense). Seule la décompression est reprise.

#include <decatrack/core/external/RexDwop.h>

#include <algorithm>
#include <array>
#include <limits>

namespace decatrack::external
{
    namespace
    {
        std::int32_t saturate (std::int64_t value) noexcept
        {
            return static_cast<std::int32_t> (std::clamp<std::int64_t> (value, std::numeric_limits<std::int32_t>::min(),
                                                                        std::numeric_limits<std::int32_t>::max()));
        }

        std::int32_t add (std::int32_t a, std::int32_t b) noexcept { return saturate (std::int64_t { a } + b); }
        std::int32_t sub (std::int32_t a, std::int32_t b) noexcept { return saturate (std::int64_t { a } - b); }

        // Bits lus du plus fort au plus faible, par mots de 32 bits gros-boutistes.
        struct BitReader
        {
            std::span<const std::uint8_t> data;
            std::size_t position = 0;
            std::uint32_t word = 0;
            int left = 0;
            bool failed = false;

            bool nextWord (std::uint32_t& out) noexcept
            {
                if (position + 4 > data.size())
                {
                    failed = true;
                    return false;
                }

                out = (std::uint32_t { data[position] } << 24) | (std::uint32_t { data[position + 1] } << 16)
                      | (std::uint32_t { data[position + 2] } << 8) | std::uint32_t { data[position + 3] };
                position += 4;
                return true;
            }

            bool bit() noexcept
            {
                if (--left < 0)
                {
                    if (! nextWord (word))
                        return false;

                    left = 31;
                }

                const bool set = (word & 0x80000000u) != 0;
                word <<= 1;
                return set;
            }

            std::uint32_t bits (int count) noexcept
            {
                if (count <= 0 || count > 31)
                {
                    failed = true;
                    return 0;
                }

                std::uint32_t result = word >> (32 - count);
                word <<= count;
                left -= count;

                if (left < 0)
                {
                    std::uint32_t next = 0;

                    if (! nextWord (next))
                        return result;

                    left += 32;
                    result |= next >> left;
                    word = next << (32 - left);
                }

                return result;
            }
        };

        // État d'un canal : cinq prédicteurs (différences d'ordre 0 à 4) et leur erreur moyenne.
        struct Channel
        {
            std::array<std::int32_t, 5> d {};
            std::array<std::uint32_t, 5> average { 2560, 2560, 2560, 2560, 2560 };
            std::uint32_t range = 2;
            int rangeBits = 0;

            void predict (int order, std::int32_t residual) noexcept
            {
                switch (order)
                {
                    case 0:
                    {
                        const auto t0 = sub (residual, d[0]), t1 = sub (t0, d[1]), t2 = sub (t1, d[2]);
                        d = { residual, t0, t1, t2, sub (t2, d[3]) };
                        break;
                    }
                    case 1:
                    {
                        const auto t1 = sub (residual, d[1]), t2 = sub (t1, d[2]), n0 = add (d[0], residual);
                        d = { n0, residual, t1, t2, sub (t2, d[3]) };
                        break;
                    }
                    case 2:
                    {
                        const auto n1 = add (d[1], residual), n0 = add (d[0], n1), t = sub (residual, d[2]);
                        d = { n0, n1, residual, t, sub (t, d[3]) };
                        break;
                    }
                    case 3:
                    {
                        const auto n2 = add (d[2], residual), n1 = add (d[1], n2), n0 = add (d[0], n1);
                        d = { n0, n1, n2, residual, sub (residual, d[3]) };
                        break;
                    }
                    default:
                    {
                        const auto n3 = add (d[3], residual), n2 = add (d[2], n3), n1 = add (d[1], n2), n0 = add (d[0], n1);
                        d = { n0, n1, n2, n3, residual };
                        break;
                    }
                }
            }

            // Valeur suivante du canal, au double de son amplitude.
            std::int32_t next (BitReader& in) noexcept
            {
                int order = 0;

                for (int i = 1; i < 5; ++i)
                    if (average[static_cast<std::size_t> (i)] < average[static_cast<std::size_t> (order)])
                        order = i;

                std::uint32_t step = (average[static_cast<std::size_t> (order)] * 3u + 36u) >> 7;
                std::uint32_t prefix = 0;

                // Partie unaire : des zéros dont le poids quadruple tous les sept.
                for (int zeros = 7; ! in.bit();)
                {
                    if (in.failed || prefix > 0xffffffffu - step)
                    {
                        in.failed = true;
                        return 0;
                    }

                    prefix += step;

                    if (--zeros == 0)
                    {
                        step <<= 2;
                        zeros = 7;
                    }
                }

                if (step < range)
                {
                    for (auto half = range >> 1; step < half; half >>= 1)
                    {
                        range = half;
                        --rangeBits;
                    }
                }
                else
                {
                    while (step >= range && range <= 0x7fffffffu)
                    {
                        range <<= 1;
                        ++rangeBits;
                    }
                }

                std::uint32_t rest = rangeBits > 0 ? in.bits (rangeBits) : 0;
                const auto threshold = std::int64_t { range } - std::int64_t { step };

                if (std::int64_t { rest } >= threshold)
                    rest = rest * 2u - static_cast<std::uint32_t> (threshold) + (in.bits (1));

                const std::uint32_t code = rest + prefix;
                predict (order, static_cast<std::int32_t> (code) ^ -static_cast<std::int32_t> (code & 1u));

                for (std::size_t i = 0; i < 5; ++i)
                    average[i] += static_cast<std::uint32_t> (d[i] ^ (d[i] >> 31)) - (average[i] >> 5);

                return d[0];
            }
        };
    }

    bool decodeDwop (std::span<const std::uint8_t> data, int channels, int bitDepth, std::size_t frames,
                     std::vector<std::int32_t>& out)
    {
        out.clear();

        // Au moins un bit par valeur : borne la taille avant d'allouer.
        if ((channels != 1 && channels != 2) || (bitDepth != 16 && bitDepth != 24) || frames == 0
            || frames > data.size() * 8 / static_cast<std::size_t> (channels))
            return false;

        const std::int64_t high = bitDepth == 24 ? 8388607 : 32767;
        const auto clip = [high] (std::int64_t v) { return static_cast<std::int32_t> (std::clamp (v, -high - 1, high)); };

        out.resize (frames * static_cast<std::size_t> (channels));
        BitReader in { data };
        std::array<Channel, 2> state;

        for (std::size_t f = 0; f < frames; ++f)
        {
            const std::int64_t first = state[0].next (in);

            if (channels == 1)
                out[f] = clip (first >> 1);
            else
            {
                // Le second canal est codé en différence avec le premier.
                const std::int64_t second = state[1].next (in);
                out[f * 2] = clip (first >> 1);
                out[f * 2 + 1] = clip ((first + second) >> 1);
            }

            if (in.failed)
            {
                out.clear();
                return false;
            }
        }

        return true;
    }
}
