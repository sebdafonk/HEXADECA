// SL MK3 HELP (clic droit sur PROJECT > MAPPING, version autonome) : un schéma du SL MkIII avec ce que fait chaque commande. Les
// diodes et les écrans sont dessinés avec les couleurs et les noms du moment.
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

        class SlHelp final : public juce::Component
        {
        public:
            explicit SlHelp (const HardwareView& v) : view (v) { setOpaque (true); }
            void mouseDown (const juce::MouseEvent&) override { setVisible (false); }

            void paint (juce::Graphics& g) override
            {
                const Colour ink (0xffe9e6de), dim (0xffa4a7ad), amber (0xffffab45), body (0xff0f1013);
                const auto frame = view.slFrame();
                const auto screens = view.slScreens();
                const auto shade = [] (fire::Rgb c)
                {
                    const auto lift = [] (int x) { return (juce::uint8) juce::roundToInt (255.0f * std::pow ((float) x / 127.0f, 1.0f / 2.2f)); };
                    return c == fire::Rgb {} ? Colour (0xff17181b) : Colour (lift (c.r), lift (c.g), lift (c.b));
                };
                g.fillAll (Colour (0xff141518));
                // Dessiné en 1300 x 890, mis à la taille de la fenêtre.
                const float scale = juce::jmin ((float) getWidth() / 1300.0f, (float) getHeight() / 890.0f);
                g.addTransform (juce::AffineTransform::scale (scale).translated (((float) getWidth() - 1300.0f * scale) * 0.5f, ((float) getHeight() - 890.0f * scale) * 0.5f));

                const auto font = [] (float size, bool bold = false) { return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain)); };
                const auto text = [&] (float size, bool bold, Colour colour, const String& s, Rect r, J j)
                {
                    g.setFont (font (size, bold));
                    g.setColour (colour);
                    g.drawFittedText (s, r.toNearestInt(), j, 2, 0.75f);
                };

                text (30, true, ink, "NOVATION SL MKIII: how HEXADECA uses it", { 40, 18, 800, 34 }, J::centredLeft);
                text (15, false, dim, "Schematic. Click anywhere to close", { 900, 24, 360, 22 }, J::centredRight);
                g.setColour (Colour (0xff232428));
                g.fillRoundedRectangle (24, 62, 1252, 650, 18);

                // Une touche : son nom dedans ; dessous, ce qu'elle fait.
                const auto key = [&] (Rect r, const String& name, const String& under, Colour fill)
                {
                    g.setColour (fill);
                    g.fillRoundedRectangle (r, 5);
                    g.setColour (amber.withAlpha (0.65f));
                    g.drawRoundedRectangle (r, 5, 1.1f);
                    text (12, true, fill.getPerceivedBrightness() > 0.6f ? juce::Colours::black : ink, name, r.reduced (2), J::centred);

                    if (under.isNotEmpty())
                        text (12, false, dim, under, { r.getCentreX() - 44, r.getBottom() + 2, 88, 30 }, J::centredTop);
                };
                const float x0 = 214, step = 62;

                // Potards et écrans.
                text (13, true, amber, "KNOBS: A to F, LEVEL, MASTER", { x0, 70, 8 * step, 16 }, J::centred);

                for (int i = 0; i < 8; ++i)
                {
                    const auto& c = screens[(size_t) i];
                    const float cx = x0 + step * (float) i + 30;
                    g.setColour (body);
                    g.fillEllipse (cx - 19, 92, 38, 38);
                    g.setColour (amber.withAlpha (0.65f));
                    g.drawEllipse (cx - 19, 92, 38, 38, 1.4f);
                    const Rect r (cx - 29, 138, 58, 92);
                    g.setColour (juce::Colours::black);
                    g.fillRect (r);
                    g.setColour (shade (c.colour[0]));
                    g.fillRect (r.withHeight (4));
                    g.setColour (shade (c.colour[2]));
                    g.fillRect (r.withTop (r.getBottom() - 4));
                    text (12, true, ink, String (c.text[0]), r.withTrimmedTop (8).withHeight (28), J::centred);
                    text (12, false, dim, String (c.text[1]), r.withTrimmedTop (38).withHeight (18), J::centred);
                    text (11.5f, true, c.lit ? juce::Colours::white : dim, String (c.text[3]), r.withTrimmedTop (68).withHeight (18), J::centred);
                }

                const auto& mid = screens[8];
                const Rect centre (x0 + 8 * step + 4, 138, 86, 92);
                g.setColour (juce::Colours::black);
                g.fillRect (centre);
                g.setColour (shade (mid.colour[0]));
                g.fillRect (centre.withHeight (4));

                for (int i = 0; i < 4; ++i)
                    text (12.5f, i == 0, i == 0 ? ink : dim, String (mid.text[(size_t) i]), centre.withTrimmedTop (10.0f + 20.0f * (float) i).withHeight (18), J::centred);

                key ({ x0 - 62, 152, 34, 24 }, "A", {}, shade (frame.rgb[sl::ledDisplayUp]));
                key ({ x0 - 62, 184, 34, 24 }, "B", "scenes", shade (frame.rgb[sl::ledDisplayDown]));
                key ({ 52, 96, 90, 32 }, "SHIFT", "as Shift + click", body);

                // Huit pistes au-dessus des pads.
                key ({ x0 - 58, 250, 50, 34 }, "GRID", "PRESET", body);

                for (int i = 0; i < 8; ++i)
                {
                    const bool faint = ! screens[(size_t) i].lit;
                    const auto own = shade (screens[(size_t) i].colour[2]);
                    key ({ x0 + step * (float) i + 2, 250, 54, 34 }, String (screens[(size_t) i].text[3]), {}, faint ? own.withMultipliedBrightness (0.6f) : own);
                }

                key ({ x0 + 8 * step + 8, 250, 66, 34 }, "OPTIONS", "SAVE\nSHIFT: reload", body);

                // Les pads.
                key ({ x0 - 58, 326, 50, 50 }, String::fromUTF8 ("\xe2\x96\xb2"), {}, body);
                key ({ x0 - 58, 390, 50, 50 }, String::fromUTF8 ("\xe2\x96\xbc"), "step page", body);

                for (int i = 0; i < sl::kPads; ++i)
                {
                    const Rect r (x0 + step * (float) (i % 8) + 1, 322.0f + 64.0f * (float) (i / 8), 56, 56);
                    const auto fill = shade (frame.rgb[(size_t) (sl::ledPad1 + i)]);
                    g.setColour (fill);
                    g.fillRoundedRectangle (r, 6);
                    text (12, true, fill.getPerceivedBrightness() > 0.6f ? juce::Colours::black : juce::Colours::white.withAlpha (0.85f), view.slPadLabel (i), r.reduced (3), J::centred);
                }

                key ({ x0 + 8 * step + 18, 328, 46, 46 }, "ALT", "solo, pick a step", shade (frame.rgb[sl::ledScene1]));
                key ({ x0 + 8 * step + 18, 406, 46, 46 }, "FILL", {}, shade (frame.rgb[sl::ledScene2]));
                text (13, true, amber, "PADS: the 16 pads of the panel, with their colours", { x0, 454, 8 * step, 16 }, J::centred);

                // Les seize touches et les curseurs.
                text (13, true, amber, "PAGES and KEYS of the panel", { 820, 78, 400, 16 }, J::centred);

                for (int i = 0; i < 16; ++i)
                    key ({ 822.0f + 50.0f * (float) (i % 8), i < 8 ? 100.0f : 176.0f, 46, 40 }, HardwareView::slSoftLabel (i), {},
                         shade (frame.rgb[(size_t) (sl::ledSoft1 + i)]).withMultipliedBrightness (0.8f));

                key ({ 1230, 110, 34, 28 }, String::fromUTF8 ("\xe2\x96\xb2"), {}, body);
                key ({ 1230, 146, 34, 28 }, String::fromUTF8 ("\xe2\x96\xbc"), "T1-8\nT9-16", body);
                text (13, true, amber, "FADERS: level of the 8 tracks shown", { 820, 240, 400, 16 }, J::centred);

                for (int t = 0; t < 8; ++t)
                {
                    const float x = 822.0f + 50.0f * (float) t;
                    g.setColour (shade (frame.rgb[(size_t) (sl::ledFader1 + t)]));
                    g.fillRoundedRectangle (x + 10, 264, 26, 6, 3);
                    g.setColour (body);
                    g.fillRoundedRectangle (x + 20, 278, 6, 150, 3);
                    g.setColour (Colour (0xff45474f));
                    g.fillRoundedRectangle (x + 8, 340, 30, 18, 4);
                    text (12, true, ink, String (screens[(size_t) t].text[3]), { x - 2, 432, 50, 16 }, J::centred);
                }

                // Le bas : édition à gauche, transport à droite.
                struct Button { const char* name; const char* does; float x; };
                static const Button bottom[] = { { "DUPLICATE", "copy. SHIFT: paste", 60 }, { "CLEAR", "clear", 160 }, { "TRACK <", "SHIFT: 8 back", 300 }, { "TRACK >", "SHIFT: 8 on", 400 },
                                                 { "<<", "undo", 660 }, { ">>", "redo", 750 }, { "STOP", "stop", 850 }, { "PLAY", "play / stop", 950 },
                                                 { "LOOP", "click. SHIFT: tap", 1050 }, { "REC", "grid rec. ALT: live", 1150 } };

                for (const auto& b : bottom)
                    key ({ b.x, 500, 76, 36 }, b.name, b.does, body);

                static const char* const lines[] = {
                    "Buttons above the pads: the tracks. SHIFT: mute, ALT: solo. The arrows beside the 16 buttons switch between tracks 1-8 and 9-16.",
                    "SHIFT + knobs: fine. SHIFT + knob 1: tempo, knob 7: SEND or HCUT (when the page has one), knob 8: crossfader.",
                    "A fader acts once it has reached the shown level. Pads with ALT: right click (with REC on, picks a step).",
                    "Keyboard: set KEYS (top of the mixer, MIX) to CH 1 to play the selected track." };

                for (int i = 0; i < 4; ++i)
                    text (15, false, ink, lines[i], { 50, 578.0f + 26.0f * (float) i, 1200, 22 }, J::centredLeft);

                text (14.5f, false, dim, "Turn it on with a right-click on PROJECT > MAPPING > SL MK3 (standalone), then press InControl on the SL. One program at a time can use it.",
                      { 40, 726, 1220, 22 }, J::centredLeft);
                text (13.5f, false, dim, "Not yet tried on a real SL MkIII.", { 40, 750, 1220, 22 }, J::centredLeft);
            }

        private:
            const HardwareView& view;
        };
    } // namespace

    void HardwareView::showSlHelp()
    {
        if (fireHelp != nullptr)
            fireHelp->setVisible (false);

        slHelp = std::make_unique<SlHelp> (*this);
        slHelp->setComponentID ("slHelp");
        editor.addAndMakeVisible (*slHelp);
        slHelp->setBounds (editor.getLocalBounds());
        slHelp->toFront (false);
    }
}
