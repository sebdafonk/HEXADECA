#pragma once

#include <juce_graphics/juce_graphics.h>

// Lettres à pixels des fenêtres vert sur noir de la façade (menus TRIG MODE, PART, PRESET / KIT).
namespace decatrack::ui::hw
{
    inline const juce::Colour kMenuBlack { 0xff0c0a08 }; // fond des menus, lettres en négatif

    // 5 x 7, une rangée par octet (bit 4 à gauche) : les seules lettres des menus.
    inline void pixelText (juce::Graphics& g, const juce::String& text, float x, float y, float size)
    {
        struct Glyph
        {
            char letter;
            unsigned char rows[7];
        };

        static constexpr Glyph kGlyphs[] = {
            { 'A', { 14, 17, 17, 31, 17, 17, 17 } }, { 'C', { 14, 17, 16, 16, 16, 17, 14 } },
            { 'D', { 30, 17, 17, 17, 17, 17, 30 } }, { 'E', { 31, 16, 16, 30, 16, 16, 31 } },
            { 'G', { 14, 17, 16, 23, 17, 17, 14 } }, { 'I', { 31, 4, 4, 4, 4, 4, 31 } },
            { 'K', { 17, 18, 20, 24, 20, 18, 17 } }, { 'L', { 16, 16, 16, 16, 16, 16, 31 } },
            { 'M', { 17, 27, 21, 21, 17, 17, 17 } }, { 'N', { 17, 25, 21, 19, 17, 17, 17 } },
            { 'O', { 14, 17, 17, 17, 17, 17, 14 } }, { 'P', { 30, 17, 17, 30, 16, 16, 16 } },
            { 'R', { 30, 17, 17, 30, 20, 18, 17 } }, { 'S', { 15, 16, 16, 14, 1, 1, 30 } },
            { 'T', { 31, 4, 4, 4, 4, 4, 4 } },       { 'V', { 17, 17, 17, 17, 17, 10, 4 } },
            { '1', { 4, 12, 4, 4, 4, 4, 14 } },      { '2', { 14, 17, 1, 2, 4, 8, 31 } },
            { '3', { 30, 1, 1, 14, 1, 1, 30 } },     { '4', { 2, 6, 10, 18, 31, 2, 2 } },
            { '/', { 1, 1, 2, 4, 8, 16, 16 } }
        };

        for (int i = 0; i < text.length(); ++i, x += 6.0f * size)
            for (const auto& glyph : kGlyphs)
                if (static_cast<juce::juce_wchar> (glyph.letter) == text[i])
                    for (int row = 0; row < 7; ++row)
                        for (int column = 0; column < 5; ++column)
                            if ((glyph.rows[row] >> (4 - column) & 1) != 0)
                                g.fillRect (x + size * (float) column, y + size * (float) row, size, size);
    }

    inline float pixelWidth (const juce::String& text, float size) { return (6.0f * (float) text.length() - 1.0f) * size; }
}
