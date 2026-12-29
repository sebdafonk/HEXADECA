#include "HardwareView.h"
#include "HardwareOctaGeometry.h"
#include "OctaStyle.h"
#include "PluginEditor.h"
#include "grid/GridStyle.h"

#include <decatrack/core/session/BankEditing.h>
#include <decatrack/core/session/ControlMapping.h>

// Mode « Octatrack behaviour » sur la façade : voyant de la colonne de gauche, cadre de l'écran, liste des
// pistes non conformes et choix de la machine. Les repères des pads, de la bande et de la grille sont dans
// les fichiers qui les dessinent.
namespace decatrack::ui
{
    using grid::font;
    using grid::mono;
    using grid::text;

    namespace
    {
        constexpr float kColumns[] = { 0.0f, 64.0f, 146.0f, 218.0f, 318.0f }; // BANK, PART, TRACK, MACHINE, EXPECTED

        void glow (juce::Graphics& g, juce::Rectangle<float> r, float corner, juce::Colour colour)
        {
            for (int i = 6; i > 0; --i)
            {
                g.setColour (colour.withAlpha (0.05f));
                g.drawRoundedRectangle (r.expanded ((float) i), corner + (float) i, 2.0f);
            }
        }
    }

    // ---- Dessin ------------------------------------------------------------------------------------

    void HardwareView::drawOctaFrame (juce::Graphics& g) const
    {
        if (! editor.project.octatrack)
            return;

        const auto r = (deckOpen() ? hw::kDeck : hw::kScreen).expanded (3.0f);
        glow (g, r, 14.0f, octa::red);
        g.setColour (octa::red);
        g.drawRoundedRectangle (r, 14.0f, 2.6f);
    }

    void HardwareView::drawOctaBadge (juce::Graphics& g) const
    {
        if (! editor.project.octatrack)
            return;

        const int count = (int) session::octaViolations (editor.project).size();
        glow (g, hw::kOctaBadge, 8.0f, octa::red);
        g.setColour (octa::red);
        g.fillRoundedRectangle (hw::kOctaBadge, 8.0f);
        g.setColour (juce::Colours::white.withAlpha (0.75f));
        g.drawRoundedRectangle (hw::kOctaBadge, 8.0f, 1.2f);
        g.setColour (juce::Colours::white);
        g.fillEllipse (hw::kOctaBadge.getX() + 7.0f, hw::kOctaBadge.getY() + (count > 0 ? 11.0f : 26.0f), 8.0f, 8.0f);

        const auto inner = hw::kOctaBadge.withTrimmedLeft (16.0f);
        const auto words = count > 0 ? inner.withTrimmedTop (4.0f).withHeight (32.0f) : inner.reduced (0.0f, 9.0f);
        const float half = words.getHeight() / 2.0f;
        text (g, "OCTATRACK", words.withHeight (half), font (count > 0 ? 12.0f : 13.5f, true), juce::Colours::white);
        text (g, "MODE", words.withTrimmedTop (half), font (count > 0 ? 12.0f : 17.0f, true), juce::Colours::white);

        if (count == 0)
            return;

        const auto pill = hw::kOctaBadge.reduced (10.0f, 0.0f).withTrimmedTop (39.0f).withHeight (17.0f);
        g.setColour (octa::warn);
        g.fillRoundedRectangle (pill, 4.0f);
        text (g, juce::String (count) + " TO FIX", pill, font (11.5f, true), octa::darkInk);
    }

    // À la place de la forme d'onde et des réglages : BANK, PART, piste, machine et ce qui est attendu.
    void HardwareView::drawOctaList (juce::Graphics& g) const
    {
        const auto found = session::octaViolations (editor.project);
        const auto ink = colours::lcdInk;
        const auto area = hw::kGraph;
        const juce::Rectangle<float> title { area.getX(), 184.0f, area.getWidth(), 20.0f };
        const int count = (int) found.size();

        if (count == 0)
            text (g, "ALL TRACKS ARE OCTATRACK COMPLIANT", title, mono (15.0f, true), colours::teal, juce::Justification::centredLeft);
        else
        {
            text (g, "NOT OCTATRACK COMPLIANT  -  " + juce::String (count) + (count == 1 ? " TRACK" : " TRACKS"), title,
                  mono (15.0f, true), octa::red, juce::Justification::centredLeft);
            const char* const names[] = { "BANK", "PART", "TRACK", "MACHINE", "EXPECTED" };

            for (int c = 0; c < 5; ++c)
                text (g, names[c], { area.getX() + 6.0f + kColumns[c], 208.0f, 90.0f, 14.0f }, mono (11.0f, true), colours::accent,
                      juce::Justification::centredLeft);
        }

        const int first = juce::jlimit (0, juce::jmax (0, count - hw::kOctaRows), octaScroll);

        for (int row = 0; row < hw::kOctaRows && first + row < count; ++row)
        {
            const auto& v = found[(size_t) (first + row)];
            const auto r = hw::octaRow (row);

            if (first + row == octaRow)
            {
                g.setColour (octa::redBack);
                g.fillRect (r);
            }

            const juce::String cells[] = { juce::String (session::bankName (v.bank)), "PART " + juce::String (v.part + 1),
                                           "T" + juce::String (v.track + 1), session::machineName (v.machine),
                                           model::isOctaMidiTrack (v.track) ? "MIDI" : "audio" };

            for (int c = 0; c < 5; ++c)
                text (g, cells[c], { r.getX() + 6.0f + kColumns[c], r.getY(), 90.0f, r.getHeight() }, mono (12.0f, true), ink,
                      juce::Justification::centredLeft);
        }

        if (count > hw::kOctaRows)
            text (g, juce::String (first + 1) + " - " + juce::String (first + hw::kOctaRows) + " of " + juce::String (count)
                         + "  (mouse wheel, up / down)",
                  { area.getX(), hw::kOctaGoTo.getY(), 400.0f, hw::kOctaGoTo.getHeight() }, mono (11.0f), ink.withAlpha (0.65f),
                  juce::Justification::centredLeft);

        const auto button = [&] (juce::Rectangle<float> r, const char* label)
        {
            g.setColour (colours::accent);
            g.drawRoundedRectangle (r, 3.0f, 1.2f);
            text (g, label, r, mono (12.0f, true), colours::accent);
        };

        if (count > 0)
            button (hw::kOctaGoTo, "GO TO TRACK");

        button (hw::kOctaDone, "DONE");
    }

    // Les six machines ; celles que la piste ne peut pas prendre sont barrées.
    void HardwareView::drawMachinePanel (juce::Graphics& g) const
    {
        const int track = editor.selectedTrack;
        const auto current = editor.sound (track).machine;
        const auto area = hw::kGraph;

        text (g, "MACHINE", { area.getX(), 188.0f, 200.0f, 20.0f }, mono (15.0f, true), colours::accent, juce::Justification::centredLeft);

        for (int i = 0; i < hw::kMachineBoxes; ++i)
        {
            const auto machine = static_cast<model::MachineType> (i);
            const auto box = hw::machineBox (i);
            const bool allowed = editor.project.allowsMachine (track, machine);
            const auto pale = colours::lcdInk.withAlpha (0.4f);

            if (machine == current)
            {
                g.setColour (allowed ? colours::accent : octa::red);
                g.fillRoundedRectangle (box, 4.0f);
            }
            else
            {
                g.setColour (allowed ? colours::accent : pale);
                g.drawRoundedRectangle (box, 4.0f, 1.4f);
            }

            text (g, session::machineName (machine), box, mono (15.0f, true),
                  machine == current ? grid::lcdBack : allowed ? colours::accent : pale);

            if (! allowed && machine != current)
            {
                g.setColour (octa::red);
                g.drawLine (box.getX() + 12.0f, box.getBottom() - 9.0f, box.getRight() - 12.0f, box.getY() + 9.0f, 1.6f);
            }
        }

        const juce::Rectangle<float> banner { area.getX(), 292.0f, area.getWidth(), 32.0f };
        g.setColour (octa::redBack);
        g.fillRoundedRectangle (banner, 4.0f);
        g.setColour (octa::red);
        g.drawRoundedRectangle (banner, 4.0f, 1.4f);
        text (g, session::lockedMessage (track), banner, mono (14.0f, true), juce::Colours::white);

        text (g, "E  MACH    |    " + juce::String (session::patternName (editor.shownPattern)) + "  PART "
                     + juce::String (editor.pattern().partIndex + 1) + "    |    OCTATRACK MODE",
              hw::kFooter, mono (12.0f, true), colours::lcdInk);
    }
}
