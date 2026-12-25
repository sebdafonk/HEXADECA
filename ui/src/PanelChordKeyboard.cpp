#include "PanelRenderer.h"

#include <algorithm>

namespace decatrack::ui
{
    using Rect = juce::Rectangle<float>;

    // Machine MIDI : clavier de trois octaves, les touches de l'accord allumées (écran de la façade).
    void drawChordKeyboard (juce::Graphics& g, Rect r, const std::vector<int>& lit)
    {
        const int lowest = lit.empty() ? 48 : *std::min_element (lit.begin(), lit.end());
        const int highest = lit.empty() ? 72 : *std::max_element (lit.begin(), lit.end());
        const int first = juce::jlimit (0, 96, (lowest - 5) / 12 * 12);
        const int octaves = juce::jlimit (3, 5, (highest - first) / 12 + 1);
        const int whites = octaves * 7;
        constexpr bool kWhite[] = { true, false, true, false, true, true, false, true, false, true, false, true };
        const float width = r.getWidth() / (float) whites;
        const auto isLit = [&] (int note) { return std::find (lit.begin(), lit.end(), note) != lit.end(); };
        int white = 0;

        for (int n = first; n < first + octaves * 12; ++n)
        {
            if (! kWhite[n % 12])
                continue;

            const Rect key { r.getX() + (float) white * width, r.getY(), width - 1.0f, r.getHeight() };
            g.setColour (colours::lcdInk.withAlpha (isLit (n) ? 0.95f : 0.2f));
            g.fillRect (key);
            ++white;
        }

        white = 0;

        for (int n = first; n < first + octaves * 12; ++n)
        {
            if (kWhite[n % 12])
            {
                ++white;
                continue;
            }

            const Rect key { r.getX() + (float) white * width - width * 0.3f, r.getY(), width * 0.6f, r.getHeight() * 0.6f };
            g.setColour (isLit (n) ? colours::accent : colours::lcdBorder.darker (0.6f));
            g.fillRect (key);
        }
    }
}
