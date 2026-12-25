#pragma once

// Fabrique un faux projet externe (project.work et bankNN.work) pour les tests d'import.

#include <decatrack/core/external/SetFiles.h>

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace decatrack::test
{
    // Bank synthétique : tout à zéro sauf les étiquettes, les p-locks et les scènes (FF = libre).
    class SetBankBuilder
    {
    public:
        explicit SetBankBuilder (std::size_t tailBytes = 12)
            : patternBytes (8 + 8 * (external::kSetTrackBytes + external::kSetMidiTrackBytes) + tailBytes),
              partsOffset (22 + 16 * patternBytes),
              bytes (partsOffset + 8 * external::kSetPartBytes + 27 + 2, 0)
        {
            tag (0, "FORM");
            tag (8, "DPS1BANK");
            bytes[21] = tailBytes == 12 ? 23 : 22; // version du fichier

            for (std::size_t p = 0; p < 16; ++p)
            {
                tag (pattern (static_cast<int> (p)), "PTRN");

                for (int t = 0; t < 8; ++t)
                {
                    tag (track (static_cast<int> (p), t), "TRAC");
                    fill (track (static_cast<int> (p), t) + 0x62, 64 * 32, 0xff);
                }

                const std::uint8_t settings[8] = { 0, 16, 2, 16, 2, 0, 0, 0 };
                std::memcpy (bytes.data() + tail (static_cast<int> (p)), settings, 8);
            }

            for (int i = 0; i < 8; ++i)
            {
                tag (part (i), "PART");
                fill (part (i) + 1643, 16 * 8 * 32, 0xff);

                // Lecture des machines Static et Flex aux valeurs d'origine : PTCH 0, RATE x1, RTIM.
                for (std::size_t t = 0; t < 8; ++t)
                    for (std::size_t machine = 0; machine < 2; ++machine)
                    {
                        const auto playback = part (i) + 0x33 + t * 30 + machine * 6;
                        bytes[playback] = 64;
                        bytes[playback + 3] = 127;
                        bytes[playback + 5] = 79;

                        // Page SETUP de lecture : LOOP et TSTR sur AUTO (1), TSNS 64.
                        const auto setup = part (i) + 0x1e3 + t * 30 + machine * 6;
                        bytes[setup] = 1;
                        bytes[setup + 4] = 1;
                        bytes[setup + 5] = 64;
                    }

                // Thru (INAB, VOL, -, INCD, VOL, -) et Pickup (PTCH, DIR, LEN, GAIN, OP, -) aux valeurs d'origine.
                for (std::size_t t = 0; t < 8; ++t)
                {
                    const std::uint8_t thru[6] = { 1, 64, 0, 0, 64, 0 };
                    const std::uint8_t pickup[6] = { 64, 2, 1, 127, 64, 1 };
                    std::memcpy (bytes.data() + part (i) + 0x33 + t * 30 + 12, thru, 6);
                    std::memcpy (bytes.data() + part (i) + 0x33 + t * 30 + 24, pickup, 6);

                    // RECORDING SETUP : INAB, INCD, RLEN, TRIG, SRC3, LOOP, FIN, FOUT, ... aux valeurs d'origine.
                    const std::uint8_t recorder[12] = { 1, 1, 64, 0, 0, 1, 0, 0, 0, 0xff, 0xff, 0 };
                    std::memcpy (bytes.data() + part (i) + 0x60b + 12 * t, recorder, 12);
                }

                // Page AMP et niveau de piste aux valeurs d'origine.
                for (std::size_t t = 0; t < 8; ++t)
                {
                    const std::uint8_t amp[6] = { 0, 127, 127, 64, 64, 127 };
                    std::memcpy (bytes.data() + part (i) + 0x123 + 24 * t + 6, amp, 6);
                    bytes[part (i) + 0x1b + 2 * t] = 108;
                }
            }
        }

        std::size_t pattern (int p) const { return 22 + static_cast<std::size_t> (p) * patternBytes; }
        std::size_t track (int p, int t) const { return pattern (p) + 8 + static_cast<std::size_t> (t) * external::kSetTrackBytes; }
        std::size_t midiTrack (int p, int t) const { return track (p, 0) + 8 * external::kSetTrackBytes + static_cast<std::size_t> (t) * external::kSetMidiTrackBytes; }
        std::size_t tail (int p) const { return midiTrack (p, 0) + 8 * external::kSetMidiTrackBytes; }
        std::size_t part (int i) const { return partsOffset + static_cast<std::size_t> (i) * external::kSetPartBytes; }

        std::uint8_t& at (std::size_t offset) { return bytes[offset]; }

        // Pose un trig (pas 0..63) ; masque gros-boutiste.
        void trig (int p, int t, int step)
        {
            bytes[track (p, t) + 9 + 7 - static_cast<std::size_t> (step / 8)] |= static_cast<std::uint8_t> (1u << (step % 8));
        }

        std::uint8_t& lock (int p, int t, int step, int index)
        {
            return bytes[track (p, t) + 0x62 + static_cast<std::size_t> (step) * 32 + static_cast<std::size_t> (index)];
        }

        const std::vector<std::uint8_t>& data() const { return bytes; }

    private:
        void tag (std::size_t offset, const char* text) { std::memcpy (bytes.data() + offset, text, std::strlen (text)); }
        void fill (std::size_t offset, std::size_t n, std::uint8_t value) { std::memset (bytes.data() + offset, value, n); }

        std::size_t patternBytes, partsOffset;
        std::vector<std::uint8_t> bytes;
    };

    inline std::string setSampleBlock (const std::string& type, int slot, const std::string& path, const std::string& extra)
    {
        return "[SAMPLE]\r\nTYPE=" + type + "\r\nSLOT=" + std::to_string (slot) + "\r\nPATH=" + path + "\r\n" + extra
             + "[/SAMPLE]\r\n";
    }

    inline std::vector<std::uint8_t> setProjectText (bool masterTrack, const std::string& samples, const std::string& settings = "")
    {
        const std::string text = "[META]\r\nTYPE=TEST PROJECT\r\n[/META]\r\n[SETTINGS]\r\nTEMPOx24=2640\r\nMASTER_TRACK="
                               + std::string (masterTrack ? "1" : "0") + "\r\n" + settings
                               + "[/SETTINGS]\r\n[STATES]\r\nBANK=0\r\nPATTERN=1\r\n[/STATES]\r\n" + samples;
        return { text.begin(), text.end() };
    }
}
