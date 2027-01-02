// AKAI FIRE HELP (clic droit sur PROJECT, version autonome) : un schéma du Fire avec ce que fait chaque commande. Les pads
// sont dessinés avec les couleurs et les noms du moment : le schéma reste juste quel que soit le mode des pads.
#include "../PluginEditor.h"
#include "HardwareView.h"

namespace decatrack::ui
{
    namespace
    {
        using juce::Colour;
        using juce::String;
        using Rect = juce::Rectangle<float>;
        using J = juce::Justification;

        class FireHelp final : public juce::Component
        {
        public:
            FireHelp (const HardwareView& v, String t) : view (v), title (std::move (t)) { setOpaque (true); }
            void mouseDown (const juce::MouseEvent&) override { setVisible (false); }

            void paint (juce::Graphics& g) override
            {
                const Colour ink (0xffe9e6de), dim (0xffa4a7ad), amber (0xffffab45), off (0xff54565d);
                g.fillAll (Colour (0xff141518));
                // Dessiné en 1300 x 890, mis à la taille de la fenêtre.
                const float scale = juce::jmin ((float) getWidth() / 1300.0f, (float) getHeight() / 890.0f);
                g.addTransform (juce::AffineTransform::scale (scale).translated (((float) getWidth() - 1300.0f * scale) * 0.5f, ((float) getHeight() - 890.0f * scale) * 0.5f));

                const auto font = [] (float size, bool bold = false) { return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain)); };
                const auto text = [&] (float size, bool bold, Colour colour, const String& s, Rect r, J j)
                {
                    g.setFont (font (size, bold));
                    g.setColour (colour);
                    g.drawText (s, r, j, true);
                };
                const auto lines = [&] (float size, Colour colour, const String& s, Rect r)
                {
                    g.setFont (font (size));
                    g.setColour (colour);
                    g.drawFittedText (s, r.toNearestInt(), J::centredTop, 3, 0.85f);
                };

                text (30, true, ink, "AKAI FIRE: how HEXADECA uses it", { 40, 20, 700, 34 }, J::centredLeft);
                text (15, false, dim, "Click anywhere to close", { 940, 26, 320, 22 }, J::centredRight);
                g.setColour (Colour (0xff232428));
                g.fillRoundedRectangle (30, 66, 1240, 640, 18);
                g.setColour (Colour (0xff45474f));
                g.drawRoundedRectangle (30, 66, 1240, 640, 18, 1.5f);

                // Une touche du Fire : son nom imprimé dedans, ce qu'elle fait dessous.
                const auto key = [&] (Rect r, const String& name, const String& does, bool used = true)
                {
                    g.setColour (Colour (0xff0f1013));
                    g.fillRoundedRectangle (r, 5);
                    g.setColour (used ? amber.withAlpha (0.7f) : off);
                    g.drawRoundedRectangle (r, 5, 1.2f);
                    text (12.5f, true, used ? ink : off, name, r, J::centred);
                    lines (13, used ? dim : off, does, { r.getCentreX() - 60, r.getBottom() + 3, 120, 50 });
                };
                const auto knob = [&] (float cx, float cy, const String& name, const String& does)
                {
                    g.setColour (Colour (0xff0f1013));
                    g.fillEllipse (cx - 26, cy - 26, 52, 52);
                    g.setColour (amber.withAlpha (0.7f));
                    g.drawEllipse (cx - 26, cy - 26, 52, 52, 1.5f);
                    g.drawLine (cx, cy - 4, cx + 12, cy - 18, 3);
                    text (12.5f, true, ink, name, { cx - 40, cy + 30, 80, 14 }, J::centred);
                    lines (13, dim, does, { cx - 52, cy + 45, 104, 50 });
                };

                key ({ 56, 98, 70, 30 }, "MODE", "knobs: A-D, or E F level master");
                for (int i = 0; i < 4; ++i)
                    knob (184.0f + 104.0f * (float) i, 112, "KNOB " + String (i + 1), i == 0 ? "encoders of the track page (SHIFT: fine)" : "ALT: the other four");
                const Rect screen { 596, 86, 230, 92 };
                g.setColour (juce::Colours::black);
                g.fillRoundedRectangle (screen, 6);
                g.setColour (off);
                g.drawRoundedRectangle (screen, 6, 1);
                text (17, true, ink, title, screen.withHeight (36), J::centred);
                lines (13.5f, dim, "Screen: track, pattern, page, the six settings, messages and the 16 steps", screen.withTrimmedTop (38).reduced (10, 4));
                knob (888, 112, "SELECT", "tempo");
                key ({ 960, 92, 66, 26 }, String::fromUTF8 ("PATTERN \xe2\x96\xb2"), {}, false);
                key ({ 960, 124, 66, 26 }, String::fromUTF8 ("PATTERN \xe2\x96\xbc"), "not used", false);
                key ({ 1048, 98, 66, 30 }, "BROWSER", "not used", false);
                key ({ 1134, 98, 52, 30 }, "GRID <", "back");
                key ({ 1196, 98, 52, 30 }, "GRID >", "next");
                text (13, false, dim, "SRC AMP LFO FX1 FX2", { 1118, 178, 146, 16 }, J::centred);
                text (13, false, dim, "ALT: next 16 steps", { 1118, 194, 146, 16 }, J::centred);

                // Les quatre MUTE/SOLO, leurs témoins, puis les 64 pads.
                const auto lamps = view.fireLamps();
                const auto frame = view.fireFrame();
                const float top = 238, rowH = 64, padW = 64;
                text (12.5f, true, ink, "MUTE / SOLO", { 40, top - 20, 100, 16 }, J::centredLeft);

                for (int row = 0; row < 4; ++row)
                {
                    const float y = top + rowH * (float) row;
                    g.setColour (Colour (0xff0f1013));
                    g.fillRoundedRectangle (44, y + 18, 34, 24, 4);
                    g.setColour (amber.withAlpha (0.7f));
                    g.drawRoundedRectangle (44, y + 18, 34, 24, 4, 1);
                    text (13, true, ink, String (row + 1), { 44, y + 18, 34, 24 }, J::centred);
                    const int state = lamps.tracks[static_cast<std::size_t> (row)];
                    g.setColour (state == 2 ? Colour (0xffff5b5b) : state == 3 ? Colour (0xff50eb82) : Colour (0xff2f6b43));
                    g.fillRoundedRectangle (86, y + 10, 8, 40, 3);
                }

                for (int i = 0; i < fire::kPads; ++i)
                {
                    const int column = i % 16;
                    const Rect r (108.0f + (padW + 7.0f) * (float) column + (column >= 8 ? 12.0f : 0.0f), top + rowH * (float) (i / 16), padW, 58);
                    const auto c = frame[static_cast<std::size_t> (i)];
                    const bool dark = c == fire::Rgb {};
                    const auto lift = [] (int x) { return (juce::uint8) juce::roundToInt (255.0f * std::pow ((float) x / 127.0f, 1.0f / 2.2f)); };
                    const auto fill = dark ? Colour (0xff17181b) : Colour (lift (c.r), lift (c.g), lift (c.b));
                    g.setColour (fill);
                    g.fillRoundedRectangle (r, 6);
                    g.setColour (fill.getPerceivedBrightness() > 0.6f ? juce::Colours::black : juce::Colours::white.withAlpha (dark ? 0.45f : 1.0f));
                    g.setFont (font (12, true));
                    g.drawFittedText (view.fireLabel (i), r.reduced (3).toNearestInt(), J::centred, 2, 0.65f);
                }

                text (13.5f, true, amber, "LEFT: tracks T1-T16 and the 16 pads", { 108, top + 4 * rowH + 2, 560, 18 }, J::centred);
                text (13.5f, true, amber, "RIGHT: the keys of the panel", { 688, top + 4 * rowH + 2, 560, 18 }, J::centred);

                // La rangée du bas.
                struct Button { const char* name; const char* does; bool used; };
                static const Button buttons[] = { { "STEP", "not used", false }, { "NOTE", "CHROM", true }, { "DRUM", "TRACKS", true }, { "PERFORM", "FILL", true },
                                                  { "SHIFT", "as Shift + click: mute, clear, paste", true }, { "ALT", "solo, pick a step, live rec", true },
                                                  { "PATTERN / SONG", "PTN. SHIFT: METRONOME", true }, { "PLAY", "play. SHIFT: clear", true }, { "STOP", "stop. SHIFT: paste", true },
                                                  { "REC", "grid rec. ALT: live. SHIFT: copy", true } };

                for (int i = 0; i < 10; ++i)
                    key ({ 66.0f + 120.0f * (float) i, 604, 100, 34 }, buttons[i].name, buttons[i].does, buttons[i].used);

                static const char* const notes[] = {
                    "MUTE / SOLO: the four tracks around the selected one (ALT: the other four of its eight). SHIFT + button: solo. Bar: dim green plays, red muted, bright green solo.",
                    "Lamps: PLAY, STOP, REC, SHIFT and PATTERN / SONG light with the state of HEXADECA.",
                    "Turn it on with a right-click on PROJECT > MAPPING > AKAI Fire, in the standalone version. Close FL Studio first: one program at a time can use the Fire." };

                for (int i = 0; i < 3; ++i)
                    text (14.5f, false, i == 2 ? dim : ink, notes[i], { 40, 724.0f + 24.0f * (float) i, 1230, 20 }, J::centredLeft);
            }

        private:
            const HardwareView& view;
            String title;
        };
    } // namespace

    void HardwareView::showFireHelp()
    {
        if (slHelp != nullptr)
            slHelp->setVisible (false);

        fireHelp = std::make_unique<FireHelp> (*this, "TRACK " + juce::String (editor.selectedTrack + 1));
        fireHelp->setComponentID ("fireHelp");
        editor.addAndMakeVisible (*fireHelp);
        fireHelp->setBounds (editor.getLocalBounds());
        fireHelp->toFront (false);
    }
}
