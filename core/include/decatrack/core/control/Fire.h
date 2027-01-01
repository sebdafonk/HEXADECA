// Akai Fire : octets, couleurs et écran OLED (128 x 64), sans JUCE pour pouvoir les tester. Akai ne documente pas le
// protocole : relevé par d'autres (github.com/jamisonx-dev/akai-fire-handler, blog SEGGER) et déjà utilisé par
// FretChord et GROOVIX. Police « classic 5x7 » : (c) 2012 Adafruit Industries, licence BSD (voir la fin du fichier).
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace decatrack::fire
{
inline constexpr int kPads = 64, kColumns = 16, kFirstPadNote = 54;

/** Boutons autour des pads, par leur note. */
enum Button { patternUp = 31, patternDown = 32, browser = 33, gridLeft = 34, gridRight = 35,
              modeKey = 26, stepKey = 44, noteKey = 45, drumKey = 46, performKey = 47, shiftKey = 48, altKey = 49, patSong = 50, play = 51, stop = 52, rec = 53,
              mute1 = 36 /* les quatre MUTE/SOLO : 36 à 39 */ };

/** Pad 0..63 (ligne par ligne, depuis le haut à gauche) d'une note ; -1 : pas un pad. */
inline constexpr int padOfNote (int note) { return note >= kFirstPadNote && note < kFirstPadNote + kPads ? note - kFirstPadNote : -1; }

struct Rgb
{
    std::uint8_t r = 0, g = 0, b = 0;                  // 0..127
    bool operator== (const Rgb&) const = default;
};
using Frame = std::array<Rgb, kPads>;

inline constexpr Rgb kWhite { 127, 127, 127 };

/** Couleur d'écran (0xRRGGBB) et intensité 0..1 vers une couleur de diode. Les LED sont linéaires, l'écran non :
    sans la correction gamma les teintes pâles tirent sur le blanc. Saturation renforcée comme sur les pads dessinés. */
inline Rgb led (std::uint32_t screen, float level)
{
    if (level <= 0) return {};
    float c[3] { (float) ((screen >> 16) & 255) / 255.0f, (float) ((screen >> 8) & 255) / 255.0f, (float) (screen & 255) / 255.0f };
    const float top = std::max ({ c[0], c[1], c[2] }), low = std::min ({ c[0], c[1], c[2] });
    if (top <= 0) return {};
    const float sat = (top - low) / top, more = std::min (1.0f, sat * 1.55f);
    for (auto& v : c) if (sat > 0) v = top - (top - v) * more / sat;
    std::uint8_t out[3];
    for (int i = 0; i < 3; ++i) out[i] = (std::uint8_t) std::lround (127.0f * std::pow (std::min (1.0f, c[i] * level), 2.2f));
    if (std::max ({ out[0], out[1], out[2] }) < 4)      // un pad allumé ne doit pas paraître éteint
        for (int i = 0; i < 3; ++i) out[i] = (std::uint8_t) std::lround (4.0f * c[i] / top);
    return { out[0], out[1], out[2] };
}

/** Données SysEx (sans F0 ni F7) pour les pads qui diffèrent de shown, ou pour tous ; vide : rien à envoyer. */
inline std::vector<std::uint8_t> padMessage (const Frame& wanted, const Frame& shown, bool all)
{
    std::vector<std::uint8_t> cells;
    for (int i = 0; i < kPads; ++i)
        if (const auto& c = wanted[(std::size_t) i]; all || ! (c == shown[(std::size_t) i]))
            cells.insert (cells.end(), { (std::uint8_t) i, c.r, c.g, c.b });
    if (cells.empty()) return {};
    std::vector<std::uint8_t> m { 0x47, 0x7F, 0x43, 0x65, (std::uint8_t) ((cells.size() >> 7) & 0x7F), (std::uint8_t) (cells.size() & 0x7F) };
    m.insert (m.end(), cells.begin(), cells.end());
    return m;
}

/** Les voyants des boutons : un Control Change par bouton, au numéro de sa note, et les quatre témoins rectangulaires à côté de
    MUTE/SOLO (CC 40 à 43 : 2 vert faible, 3 rouge fort, 4 vert fort). La teinte d'un bouton dépend des sources : l'état se lit à l'intensité. */
struct Lamps
{
    bool playing = false, recording = false, metronome = false, shift = false;
    std::array<int, 4> tracks {};                    // par témoin : 0 aucune piste, 1 elle joue, 2 muette, 3 en solo
    bool operator== (const Lamps&) const = default;
};
using LampMessages = std::array<std::array<std::uint8_t, 3>, 13>;
inline LampMessages lampMessages (const Lamps& l, bool off = false)
{
    LampMessages out {}; std::size_t n = 0;
    auto add = [&] (int number, int value) { out[n++] = { 0xB0, (std::uint8_t) number, (std::uint8_t) (off ? 0 : value) }; };
    add (play, l.playing ? 3 : 1); add (stop, l.playing ? 1 : 2); add (rec, l.recording ? 3 : 1); add (patSong, l.metronome ? 3 : 0); add (shiftKey, l.shift ? 3 : 0);
    static constexpr int row[4] = { 0, 2, 3, 4 };
    for (int i = 0; i < 4; ++i) { add (mute1 + i, l.tracks[(std::size_t) i] >= 2 ? 2 : 0); add (40 + i, row[l.tracks[(std::size_t) i] & 3]); }
    return out;
}

/** Vrai pour le nom d'un port MIDI du Fire. */
inline bool isFirePort (std::string name)
{
    for (auto& c : name) if (c >= 'A' && c <= 'Z') c = (char) (c - 'A' + 'a');
    return name.find ("fl studio fire") != std::string::npos || name.find ("akai fire") != std::string::npos
        || (name.size() >= 4 && name.compare (name.size() - 4, 4, "fire") == 0);
}
inline constexpr std::uint8_t kFont[95 * 5] {                 // les caractères 32 à 126, une colonne par octet
    0,0,0,0,0,0,0,95,0,0,0,7,0,7,0,20,127,20,127,20,36,42,127,42,18,
    35,19,8,100,98,54,73,86,32,80,0,8,7,3,0,0,28,34,65,0,0,65,34,28,0,
    42,28,127,28,42,8,8,62,8,8,0,0,112,48,0,8,8,8,8,8,0,0,96,96,0,
    32,16,8,4,2,62,81,73,69,62,0,66,127,64,0,114,73,73,73,70,33,65,73,77,51,
    24,20,18,127,16,39,69,69,69,57,60,74,73,73,49,65,33,17,9,7,54,73,73,73,54,
    70,73,73,41,30,0,0,20,0,0,0,64,52,0,0,0,8,20,34,65,20,20,20,20,20,
    0,65,34,20,8,2,1,89,9,6,62,65,93,89,78,124,18,17,18,124,127,73,73,73,54,
    62,65,65,65,34,127,65,65,65,62,127,73,73,73,65,127,9,9,9,1,62,65,65,81,115,
    127,8,8,8,127,0,65,127,65,0,32,64,65,63,1,127,8,20,34,65,127,64,64,64,64,
    127,2,28,2,127,127,4,8,16,127,62,65,65,65,62,127,9,9,9,6,62,65,81,33,94,
    127,9,25,41,70,38,73,73,73,50,3,1,127,1,3,63,64,64,64,63,31,32,64,32,31,
    63,64,56,64,63,99,20,8,20,99,3,4,120,4,3,97,89,73,77,67,0,127,65,65,65,
    2,4,8,16,32,0,65,65,65,127,4,2,1,2,4,64,64,64,64,64,0,3,7,8,0,
    32,84,84,120,64,127,40,68,68,56,56,68,68,68,40,56,68,68,40,127,56,84,84,84,24,
    0,8,126,9,2,24,36,36,28,120,127,8,4,4,120,0,68,125,64,0,32,64,64,61,0,
    127,16,40,68,0,0,65,127,64,0,124,4,120,4,120,124,8,4,4,120,56,68,68,68,56,
    124,24,36,36,24,24,36,36,24,124,124,8,4,4,8,72,84,84,84,36,4,4,63,68,36,
    60,64,64,32,124,28,32,64,32,28,60,64,48,64,60,68,40,16,40,68,76,16,16,16,124,
    68,100,84,76,68,0,8,54,65,0,0,0,119,0,0,0,65,54,8,0,2,1,2,4,2,
};

struct Screen
{
    std::array<std::uint8_t, 1175> data { 0x00, 0x07, 0x00, 0x7F };   // 8 bandes, 128 colonnes, puis les points
    bool operator== (const Screen&) const = default;

    void plot (int x, int y)
    {
        static constexpr std::uint8_t bit[8][7] {
            { 13, 19, 25, 31, 37, 43, 49 }, { 0, 20, 26, 32, 38, 44, 50 }, { 1, 7, 27, 33, 39, 45, 51 }, { 2, 8, 14, 34, 40, 46, 52 },
            { 3, 9, 15, 21, 41, 47, 53 }, { 4, 10, 16, 22, 28, 48, 54 }, { 5, 11, 17, 23, 29, 35, 55 }, { 6, 12, 18, 24, 30, 36, 42 } };
        if (x < 0 || x >= 128 || y < 0 || y >= 64) return;
        const int across = x + 128 * (y / 8), at = bit[y % 8][across % 7];
        data[(std::size_t) (4 + across / 7 * 8 + at / 7)] |= (std::uint8_t) (1 << at % 7);
    }

    void fill (int x, int y, int w, int h)
    {
        for (int j = y; j < y + h; ++j)
            for (int i = x; i < x + w; ++i) plot (i, j);
    }
    bool at (int x, int y) const                       // pour les tests et les images de la documentation
    {
        Screen one; one.plot (x, y);
        for (std::size_t i = 4; i < data.size(); ++i) if (one.data[i] != 0) return (data[i] & one.data[i]) != 0;
        return false;
    }

    /** Texte ASCII ; un caractère fait 6 x 8 points, fois scale. Les autres caractères deviennent des « ? ». */
    void text (const std::string& s, int x, int y, int scale = 1)
    {
        for (const char raw : s)
        {
            const int c = (raw >= 32 && raw < 127 ? raw : '?') - 32;
            for (int col = 0; col < 5; ++col)
                for (int row = 0; row < 8; ++row)
                    if (kFont[c * 5 + col] >> row & 1)
                        for (int i = 0; i < scale; ++i)
                            for (int j = 0; j < scale; ++j) plot (x + col * scale + i, y + row * scale + j);
            x += 6 * scale;
        }
    }
};

/** Données SysEx (sans F0 ni F7) de l'écran entier. */
inline std::vector<std::uint8_t> screenMessage (const Screen& s)
{
    const auto n = s.data.size();
    std::vector<std::uint8_t> m { 0x47, 0x7F, 0x43, 0x0E, (std::uint8_t) ((n >> 7) & 0x7F), (std::uint8_t) (n & 0x7F) };
    m.insert (m.end(), s.data.begin(), s.data.end());
    return m;
}
} // namespace decatrack::fire

// Adafruit GFX « classic 5x7 » : Copyright (c) 2012 Adafruit Industries. All rights reserved. Redistribution and use in
// source and binary forms, with or without modification, are permitted provided that the following conditions are met:
// redistributions of source code must retain the above copyright notice, this list of conditions and the following
// disclaimer; redistributions in binary form must reproduce them in the documentation and/or other materials provided
// with the distribution. THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND ANY EXPRESS OR
// IMPLIED WARRANTIES ARE DISCLAIMED.
