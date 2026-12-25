#include "HardwareView.h"
#include "HardwarePixel.h"
#include "HardwarePresetGeometry.h"
#include "PluginEditor.h"
#include "grid/GridStyle.h"

#include <algorithm>

// Façade : le navigateur de presets et de kits, dessiné à la place de l'écran.
namespace decatrack::ui
{
    using grid::font;
    using grid::lcd;
    using grid::mono;
    using grid::text;

    namespace
    {
        using Browser = PresetBrowser;
        namespace at = hw::preset;

        juce::String utf8 (const std::string& t) { return juce::String::fromUTF8 (t.data(), (int) t.size()); }

        // Bouton ou étiquette : plein quand il est choisi, sinon un liseré.
        void pill (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& label, bool on, float size = 13.0f)
        {
            g.setColour (on ? colours::teal : hw::kMenuBlack);
            g.fillRoundedRectangle (r, 5.0f);
            g.setColour (colours::teal.withAlpha (on ? 1.0f : 0.7f));
            g.drawRoundedRectangle (r, 5.0f, 1.0f);
            text (g, label, r, font (size, true), on ? hw::kMenuBlack : colours::teal);
        }

        void window (juce::Graphics& g, juce::Rectangle<float> r)
        {
            g.setColour (hw::kMenuBlack);
            g.fillRect (r);
            g.setColour (colours::teal);
            g.drawRect (r, 2.4f);
        }

        void padlock (juce::Graphics& g, float x, float y, juce::Colour colour)
        {
            g.setColour (colour);
            g.fillRoundedRectangle (x, y + 6.0f, 13.0f, 10.0f, 1.5f);
            juce::Path arc;
            arc.addCentredArc (x + 6.5f, y + 6.0f, 4.0f, 5.0f, 0.0f, -juce::MathConstants<float>::halfPi,
                               juce::MathConstants<float>::halfPi, true);
            g.strokePath (arc, juce::PathStrokeType (2.0f));
        }

        void drawRow (juce::Graphics& g, const Browser& state, const PresetRow& row, int line, bool chosen)
        {
            const auto r = at::row (line);
            const bool marked = std::find (state.marked.begin(), state.marked.end(), row.slot) != state.marked.end();

            if (chosen)
            {
                g.setColour (colours::teal);
                g.fillRoundedRectangle (r, 6.0f);
            }

            const auto ink = chosen ? hw::kMenuBlack : colours::lcdInk;

            if (marked)
            {
                g.setColour (chosen ? hw::kMenuBlack : colours::teal);
                g.fillRect (r.getX() + 2.0f, r.getCentreY() - 3.5f, 6.0f, 7.0f);
            }

            text (g, juce::String (row.slot + 1).paddedLeft ('0', 3), r.withTrimmedLeft (11.0f).withWidth (40.0f), mono (14.0f, true),
                  ink, juce::Justification::centredLeft);
            text (g, row.empty ? juce::String ("- empty -") : utf8 (row.name), r.withTrimmedLeft (62.0f).withWidth (270.0f),
                  font (15.0f, true), row.empty ? ink.withAlpha (0.45f) : ink, juce::Justification::centredLeft);

            if (row.locked)
                padlock (g, r.getX() + 339.0f, r.getY() + 2.0f, ink);

            float x = r.getX() + 381.0f;
            int shown = 0;

            for (int tag = 0; tag < model::kNumPresetTags && shown < 2; ++tag)
            {
                if ((row.tags >> tag & 1u) == 0)
                    continue;

                const juce::String name (model::kPresetTagNames[tag]);
                const juce::Rectangle<float> box (x, r.getY() + 2.0f, 16.0f + 8.0f * (float) name.length(), 16.0f);
                g.setColour (ink.withAlpha (0.7f));
                g.drawRoundedRectangle (box, 4.0f, 1.0f);
                text (g, name, box, font (10.0f, true), ink);
                x = box.getRight() + 9.0f;
                ++shown;
            }
        }
    }

    void HardwareView::drawPresets (juce::Graphics& g) const
    {
        const auto& state = *editor.presets;
        const bool preset = state.isPreset();
        const bool pool = state.mode == Browser::Mode::Pool;

        lcd (g, hw::kScreen);
        g.setColour (hw::kMenuBlack);
        g.fillRoundedRectangle (hw::kScreen.reduced (4.0f), 6.0f);

        // Titre, et à droite ce qui est visé.
        const auto track = "T" + juce::String (editor.selectedTrack + 1);
        const auto part = "PART " + juce::String (editor.pattern().partIndex + 1);
        const auto what = juce::String (preset ? "PRESET" : "KIT");
        juce::String title, target;

        switch (state.mode)
        {
            case Browser::Mode::Load:
            {
                title = "LOAD " + what + "  >  " + (preset ? track : part);
                const auto file = editor.makeScreenInfo().fileName;
                target = preset ? track + "  " + file : part;
                break;
            }
            case Browser::Mode::Save:
                title = "SAVE " + what + "  <  " + (preset ? track : part);
                target = "Pick a slot, then name it";
                break;
            case Browser::Mode::Manage:
                title = "MANAGE " + what + "S";
                target = juce::String ((int) state.marked.size()) + " selected";
                break;
            case Browser::Mode::Pool:
                title = "PRESET POOL";
                target = juce::String ((int) editor.project.pool->size()) + " / " + juce::String (model::kMaxPoolPresets)
                         + (state.marked.empty() ? juce::String() : "   " + juce::String ((int) state.marked.size()) + " selected");
                break;
        }

        const juce::Rectangle<float> head (194.0f, 113.0f, 860.0f, 20.0f);
        text (g, title, head, font (17.0f, true), colours::teal, juce::Justification::centredLeft);
        text (g, target, head, font (13.0f, true), colours::lcdInk, juce::Justification::centredRight);

        if (! pool)
            for (int b = 0; b < session::kPresetBanks; ++b)
                pill (g, at::bankTab (b), juce::String::charToString ((juce::juce_wchar) ('A' + b)), b == state.bank);

        juce::String filters = pool ? juce::String ("Presets saved with the project")
                                    : "BANK " + juce::String::charToString ((juce::juce_wchar) ('A' + state.bank)) + "  /  256 slots";

        if (state.alphabetic)
            filters << "   ABC";

        if (state.filter != 0)
            filters << "   TAGS";

        if (state.search.isNotEmpty())
            filters << "   \"" << state.search << "\"";

        if (state.panel != Browser::Panel::Search)
            text (g, filters, { pool ? 194.0f : 570.0f, 136.0f, 480.0f, 20.0f }, font (12.0f), colours::teal.withAlpha (0.65f),
                  juce::Justification::centredLeft);
        else
            text (g, "SEARCH", { 510.0f, 136.0f, 56.0f, 20.0f }, font (12.0f, true), colours::teal);

        for (int line = 0; line < Browser::kRows; ++line)
        {
            const int index = state.scroll + line;

            if (index < (int) state.rows.size())
                drawRow (g, state, state.rows[(std::size_t) index], line, index == state.cursor);
        }

        if (state.rows.empty())
            text (g, pool && editor.project.pool->empty() ? "The pool is empty : add presets from LOAD or MANAGE (Left)"
                                                          : "Nothing to show",
                  at::row (4), font (14.0f), colours::teal.withAlpha (0.6f));
        else if ((int) state.rows.size() > Browser::kRows) // position dans la liste
        {
            const float height = at::row (Browser::kRows - 1).getBottom() - at::row (0).getY();
            const float size = juce::jmax (14.0f, height * (float) Browser::kRows / (float) state.rows.size());
            const float y = at::row (0).getY()
                            + (height - size) * (float) state.scroll / (float) ((int) state.rows.size() - Browser::kRows);
            g.setColour (colours::teal.withAlpha (0.5f));
            g.fillRoundedRectangle (1058.0f, y, 4.0f, size, 2.0f);
        }

        const char* enter = state.mode == Browser::Mode::Load ? "Enter: load" : state.picking() ? "Enter: select" : "Enter: save here";
        const char* const words[] = { enter, state.mode == Browser::Mode::Save ? "" : "Pads: preview", "Left: sort",
                                      "Right: operations", "Esc: close" };

        for (int i = 0; i < 5; ++i)
            text (g, words[i], at::footer (i), font (12.0f), colours::teal.withAlpha (0.65f), juce::Justification::centredLeft);

        drawPresetPanel (g);
    }

    // Ce qui est posé sur la liste : panneaux de tri et d'opérations, fenêtres du nom, des étiquettes et de
    // confirmation.
    void HardwareView::drawPresetPanel (juce::Graphics& g) const
    {
        const auto& state = *editor.presets;
        const auto panel = state.panel;

        if (panel == Browser::Panel::Sort || panel == Browser::Panel::Ops || panel == Browser::Panel::Bank
            || panel == Browser::Panel::CopyTo)
        {
            const auto box = at::panel (panel);
            window (g, box);
            const juce::String heading = panel == Browser::Panel::Sort    ? "SORT"
                                         : panel == Browser::Panel::Bank  ? "SELECT BANK"
                                         : panel == Browser::Panel::CopyTo ? "COPY TO BANK"
                                         : state.mode == Browser::Mode::Pool ? "POOL OPERATIONS"
                                         : state.isPreset()                  ? "PRESET OPERATIONS"
                                                                             : "KIT OPERATIONS";
            text (g, heading, box.withHeight (28.0f).reduced (14.0f, 0.0f), font (12.0f, true), colours::teal.withAlpha (0.65f),
                  juce::Justification::centredLeft);
            const auto entries = editor.presetEntries();

            for (int i = 0; i < (int) entries.size(); ++i)
            {
                const auto r = at::item (box, i);

                if (i == state.panelIndex)
                {
                    g.setColour (colours::teal);
                    g.fillRoundedRectangle (r, 5.0f);
                }

                text (g, entries[(std::size_t) i].label, r.reduced (8.0f, 0.0f), font (13.0f, true),
                      i == state.panelIndex ? hw::kMenuBlack : colours::teal, juce::Justification::centredLeft);
            }

            return;
        }

        if (panel == Browser::Panel::Confirm)
        {
            window (g, at::kConfirm);
            text (g, state.question, at::kConfirm.withHeight (76.0f).reduced (12.0f, 0.0f), font (16.0f, true), colours::lcdInk);
            pill (g, at::kConfirmYes, "YES", true);
            pill (g, at::kConfirmNo, "NO", false);
            return;
        }

        const bool naming = panel == Browser::Panel::Name;

        if (! naming && panel != Browser::Panel::Tags && panel != Browser::Panel::Filter)
            return;

        window (g, at::kDialog);

        if (naming)
            text (g, "NAME  (type on the keyboard)", { at::kNameField.getX(), 134.0f, 400.0f, 16.0f }, font (12.0f, true),
                  colours::teal.withAlpha (0.65f), juce::Justification::centredLeft);

        else
            text (g, panel == Browser::Panel::Filter ? "FILTER TAGS" : "EDIT TAGS",
                  { at::kNameField.getX(), 150.0f, 400.0f, 24.0f }, font (17.0f, true), colours::teal,
                  juce::Justification::centredLeft);

        const bool chips = state.isPreset() && (! naming || state.saving);

        if (chips)
        {
            text (g, panel == Browser::Panel::Filter ? "Show the presets that have every chosen tag"
                                                     : "TAGS  (click to add or remove, the first two show in the list)",
                  { at::kNameField.getX(), 191.0f, 560.0f, 18.0f }, font (12.0f, true), colours::teal.withAlpha (0.65f),
                  juce::Justification::centredLeft);
            const auto chosen = panel == Browser::Panel::Filter ? state.filter : state.tags;

            for (int tag = 0; tag < model::kNumPresetTags; ++tag)
                pill (g, at::chip (tag), model::kPresetTagNames[tag], (chosen >> tag & 1u) != 0, 12.0f);
        }

        pill (g, at::kDialogOk, naming ? (state.saving ? "SAVE" : "RENAME") : "OK", true);
        pill (g, at::kDialogCancel, "Cancel", false);
    }
}
