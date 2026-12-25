#include "InspectorView.h"
#include "GridStyle.h"
#include "PanelSkin.h"
#include "PluginEditor.h"

// Grand écran : la vue ouverte et son en-tête, dans l'habillage de la façade.
namespace decatrack::ui
{
    using grid::font;
    using grid::mono;
    using grid::text;

    void InspectorView::paint (juce::Graphics& g)
    {
        if (view() == View::Closed)
            return; // la façade le referme au prochain geste ou au minuteur

        const ScopedHardwareSkin skin;
        const auto whole = area();
        g.addTransform (juce::AffineTransform::translation (-whole.getX(), -whole.getY())
                            .scaled ((float) getWidth() / whole.getWidth()));
        drawHeader (g);

        switch (view())
        {
            case View::Slices:  drawSlices (g); break;
            case View::Slots:   drawSlots (g); break;
            case View::Mixer:   drawMixer (g); break;
            case View::Browser: drawBrowser (g); break;
            case View::Closed:  break;
        }

        if (editor.inSceneMode()) // les encodeurs écrivent dans la scène
        {
            g.setColour (colours::accent);
            g.drawRoundedRectangle (whole.reduced (1.0f), 8.0f, 2.0f);
        }
    }

    void InspectorView::drawHeader (juce::Graphics& g) const
    {
        if (view() == View::Mixer)
            return; // la bande du mixer occupe tout l'en-tête

        const int track = editor.selectedTrack;
        text (g, "T" + juce::String (track + 1), { 18, 214, 40, 28 }, font (14.0f, true), colours::teal, juce::Justification::centredLeft);
        text (g, editor.makeScreenInfo().slotText, { 58, 214, 122, 28 }, mono (13.0f), colours::teal, juce::Justification::centredLeft);

        const bool midi = model::isMidiMachine (editor.sound (track).machine); // NOTE, ARP, CTRL à la place de SRC, AMP, FX
        const char* tabs[] = { midi ? "NOTE" : "SRC", midi ? "ARP" : "AMP", "LFO", midi ? "CTRL" : "FX" };

        for (int tab = 0; tab < 4; ++tab)
        {
            KeyLook look;
            look.light = colours::teal;
            look.glow = tab == shownTab() ? 1.0f : 0.0f;
            drawKey (g, { ControlKind::Key, tabKey (tab), tabs[tab], {}, -1 }, look);
        }

        if (view() == View::Slots || view() == View::Mixer || view() == View::Browser)
            return; // leur propre bande

        if (strip() == Strip::Step)
            drawStepInfo (g);
        else
            drawStrip (g);
    }
}
