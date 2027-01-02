// Novation SL MkIII, port InControl : octets, sans JUCE pour pouvoir les tester. Numéros relevés dans deux pilotes publics
// (github.com/WidnerM/GP-SL-MK3 et le script SL_MkIII d'Ableton Live) ; tout passe sur le canal 16.
#pragma once
#include "Fire.h"                                           // Rgb et led()
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace decatrack::sl
{
using fire::Rgb;

/** Les commandes, par leur numéro de CC. */
enum Control { knob1 = 21, fader1 = 41, select1 = 51, soft1 = 59, displayUp = 81, displayDown = 82, scene1 = 83, scene2 = 84,
               padsUp = 85, padsDown = 86, bankUp = 87, bankDown = 88, grid = 89, options = 90, shiftKey = 91, duplicate = 92,
               clearKey = 93, trackLeft = 102, trackRight = 103, rewind = 112, forward = 113, stop = 114, play = 115, loop = 116, record = 117 };

inline constexpr int kPads = 16, kColumns = 8, kLeds = 64;
/** Pads : notes 96 à 103 en haut, 112 à 119 en bas. */
inline constexpr int padNote (int pad) { return pad < 8 ? 96 + pad : 112 + pad - 8; }
inline constexpr int padOfNote (int note) { return note >= 96 && note < 104 ? note - 96 : note >= 112 && note < 120 ? note - 112 + 8 : -1; }

/** Diodes adressées en RVB par SysEx. */
enum Led { ledPadsUp = 0, ledPadsDown = 1, ledScene1 = 2, ledScene2 = 3, ledSoft1 = 12, ledBankUp = 28, ledBankDown = 29,
           ledRecord = 32, ledRewind = 33, ledForward = 34, ledStop = 35, ledPad1 = 38, ledFader1 = 54, ledDisplayUp = 62, ledDisplayDown = 63 };

/** Ce que montrent les diodes : les unes en RVB (par numéro de diode), les autres par couleur de palette (par numéro de CC). */
struct Frame
{
    std::array<Rgb, kLeds> rgb {};
    std::array<std::uint8_t, 128> palette {};
    bool operator== (const Frame&) const = default;
};
inline constexpr std::array<int, 17> kPaletteButtons { 51, 52, 53, 54, 55, 56, 57, 58, grid, options, shiftKey, duplicate, clearKey, trackLeft, trackRight, play, loop };
// 36 et 37 (sans doute PLAY et LOOP, pilotés par palette) sont laissées tranquilles.
inline bool hasRgbLed (int led) { return (led >= 0 && led <= 3) || (led >= ledSoft1 && led <= ledBankDown) || (led >= ledRecord && led <= ledStop) || (led >= ledPad1 && led <= ledDisplayDown); }

/** La couleur de palette la plus proche, pour les boutons qui ne reçoivent pas de RVB ; faible : la même, atténuée. */
inline std::uint8_t paletteFor (std::uint32_t screen, bool faint)
{
    struct Entry { int r, g, b; std::uint8_t full, dim; };
    static constexpr Entry table[] { { 255, 0, 0, 5, 7 }, { 255, 127, 0, 9, 11 }, { 255, 220, 0, 97, 125 }, { 0, 255, 0, 21, 27 }, { 0, 255, 170, 29, 31 },
                                     { 0, 190, 255, 37, 39 }, { 0, 80, 255, 41, 43 }, { 135, 80, 255, 49, 51 }, { 255, 0, 255, 53, 55 }, { 255, 80, 160, 57, 59 }, { 255, 255, 255, 3, 1 } };
    const int r = (int) ((screen >> 16) & 255), g = (int) ((screen >> 8) & 255), b = (int) (screen & 255);
    // Comparées à pleine intensité : une teinte pâle ou sombre garde sa couleur.
    const int top = std::max ({ r, g, b }), low = std::min ({ r, g, b });
    const auto full = [top, low] (int v) { return top == low ? 255 : (v - low) * 255 / (top - low); };
    const Entry* best = &table[0]; long nearest = 1 << 30;
    for (const auto& e : table)
    {
        const long dr = full (r) - e.r, dg = full (g) - e.g, db = full (b) - e.b, d = dr * dr + dg * dg + db * db;
        if (d < nearest) { nearest = d; best = &e; }
    }
    return faint ? best->dim : best->full;
}

using Bytes = std::vector<std::uint8_t>;                    // SysEx sans F0 ni F7
inline Bytes header (std::uint8_t command) { return { 0x00, 0x20, 0x29, 0x02, 0x0A, 0x01, command }; }
inline Bytes layoutMessage (bool knobs) { auto m = header (0x01); m.push_back (knobs ? 1 : 0); return m; }

/** Les diodes qui diffèrent de shown, ou toutes. RVB : un SysEx par diode ; palette : un Control Change au canal 16. */
struct LedMessages { std::vector<Bytes> sysex; std::vector<std::array<std::uint8_t, 3>> cc; };
inline LedMessages ledMessages (const Frame& wanted, const Frame& shown, bool all)
{
    LedMessages out;
    for (int i = 0; i < kLeds; ++i)
        if (const auto& c = wanted.rgb[(std::size_t) i]; hasRgbLed (i) && (all || ! (c == shown.rgb[(std::size_t) i])))
        {
            auto m = header (0x03); m.insert (m.end(), { (std::uint8_t) i, 0x01, c.r, c.g, c.b }); out.sysex.push_back (std::move (m));
        }
    for (int n : kPaletteButtons)
        if (all || wanted.palette[(std::size_t) n] != shown.palette[(std::size_t) n]) out.cc.push_back ({ 0xBF, (std::uint8_t) n, wanted.palette[(std::size_t) n] });
    return out;
}

/** Une colonne d'écran : 0 à 7 sous les potards, 8 : l'écran central. */
struct Column
{
    std::array<std::string, 4> text;                        // potards : 0 nom, 1 valeur, 3 libellé du bouton dessous
    std::array<Rgb, 3> colour {};                           // 0 barre du haut, 1 potard, 2 barre du bas
    int knob = 0; bool lit = false;                         // position 0..127 ; libellé du bas mis en avant
    bool operator== (const Column&) const = default;
};
using Screens = std::array<Column, kColumns + 1>;

inline constexpr std::size_t kTextLength = 9, kNoticeLength = 18, kMessageLimit = 240;
inline void append (Bytes& m, const std::string& text, std::size_t most)
{
    for (std::size_t i = 0; i < text.size() && i < most; ++i) m.push_back ((std::uint8_t) (text[i] >= 32 && text[i] < 127 ? text[i] : '?'));
    m.push_back (0);
}

/** Les propriétés qui ont changé (ou toutes), groupées en messages d'au plus kMessageLimit octets. */
inline std::vector<Bytes> screenMessages (const Screens& wanted, const Screens& shown, bool all)
{
    std::vector<Bytes> out; Bytes m = header (0x02); const auto empty = m.size();
    auto add = [&] (const Bytes& change)
    {
        if (m.size() + change.size() > kMessageLimit) { out.push_back (m); m = header (0x02); }
        m.insert (m.end(), change.begin(), change.end());
    };
    for (int x = 0; x <= kColumns; ++x)
    {
        const auto& w = wanted[(std::size_t) x]; const auto& s = shown[(std::size_t) x]; const auto col = (std::uint8_t) x;
        for (int i = 0; i < 4; ++i)
            if (all || w.text[(std::size_t) i] != s.text[(std::size_t) i])
            {
                Bytes c { col, 0x01, (std::uint8_t) i }; append (c, w.text[(std::size_t) i], kTextLength); add (c);
            }
        for (int i = 0; i < 3; ++i)
            if (all || ! (w.colour[(std::size_t) i] == s.colour[(std::size_t) i]))
                add ({ col, 0x04, (std::uint8_t) i, w.colour[(std::size_t) i].r, w.colour[(std::size_t) i].g, w.colour[(std::size_t) i].b });
        if (x < kColumns)
        {
            if (all || w.knob != s.knob) add ({ col, 0x03, 0x00, (std::uint8_t) std::clamp (w.knob, 0, 127) });
            if (all || w.lit != s.lit) add ({ col, 0x03, 0x01, (std::uint8_t) (w.lit ? 1 : 0) });
        }
    }
    if (m.size() > empty) out.push_back (m);
    return out;
}

/** Message bref au centre : deux lignes, coupées entre les mots. */
inline Bytes noticeMessage (const std::string& text)
{
    std::string first = text, second;
    if (text.size() > kNoticeLength)
    {
        auto cut = text.rfind (' ', kNoticeLength);
        if (cut == std::string::npos || cut == 0) cut = kNoticeLength;
        first = text.substr (0, cut); second = text.substr (cut + (text[cut] == ' ' ? 1 : 0));
    }
    auto m = header (0x04); append (m, first, kNoticeLength); append (m, second, kNoticeLength); return m;
}

inline std::string lower (std::string s) { for (auto& c : s) if (c >= 'A' && c <= 'Z') c = (char) (c - 'A' + 'a'); return s; }
/** Le port des commandes, des écrans et des diodes. Windows : « MIDIIN2 (Novation SL MkIII) » ; macOS : « ... InControl ». */
inline bool isControlPort (const std::string& name)
{
    const auto n = lower (name);
    if (n.find ("sl mkiii") == std::string::npos && n.find ("sl mk3") == std::string::npos) return false;
    return n.find ("incontrol") != std::string::npos || n.find ("midiin2") != std::string::npos || n.find ("midiout2") != std::string::npos
        || (n.size() >= 6 && n.compare (n.size() - 6, 6, "midi 2") == 0);
}
/** Le port du clavier lui-même. */
inline bool isKeysPort (const std::string& name)
{
    const auto n = lower (name);
    if (n.find ("sl mkiii") == std::string::npos && n.find ("sl mk3") == std::string::npos) return false;
    return ! isControlPort (name) && n.find ("midiin3") == std::string::npos && n.find ("midiout3") == std::string::npos
        && ! (n.size() >= 6 && n.compare (n.size() - 6, 6, "midi 3") == 0);
}
} // namespace decatrack::sl
