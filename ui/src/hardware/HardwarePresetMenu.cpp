#include "HardwareView.h"
#include "HardwareGeometry.h"
#include "HardwarePixel.h"
#include "PluginEditor.h"
#include "grid/GridStyle.h"

// Façade : la fenêtre PRESET / KIT (touche du même nom, ou L), dans le style des menus TRIG MODE et PART.
namespace decatrack::ui
{
    namespace
    {
        constexpr int kNumItems = 7; // PRESET : LOAD, SAVE, MANAGE, POOL ; KIT : LOAD, SAVE, MANAGE
        constexpr const char* kNames[kNumItems] = { "LOAD", "SAVE", "MANAGE", "POOL", "LOAD", "SAVE", "MANAGE" };
        constexpr int kPresetItems = 4; // les premiers : PRESET ; les suivants : KIT
        const auto kBox = juce::Rectangle<float> (520.0f, 236.0f).withCentre (hw::kScreen.getCentre()); // tient dans l'écran

        float columnLeft (int column) { return kBox.getX() + 19.0f + 250.0f * (float) column; }

        juce::Rectangle<float> itemBounds (int index)
        {
            const int column = index < kPresetItems ? 0 : 1, row = index - kPresetItems * column;
            return { columnLeft (column), kBox.getY() + 82.0f + 32.4f * (float) row, 232.0f, 31.0f };
        }
    }

    int HardwareView::presetMenuItems() noexcept { return kNumItems; }

    // Flèches gauche et droite : la même ligne dans l'autre colonne (POOL, seul sur la sienne : MANAGE).
    void HardwareView::stepPresetColumn()
    {
        menuIndex = menuIndex < kPresetItems ? juce::jmin (menuIndex + kPresetItems, kNumItems - 1) : menuIndex - kPresetItems;
    }

    void HardwareView::choosePresetMenu (int item)
    {
        using Mode = PresetBrowser::Mode;
        constexpr Mode kModes[kNumItems] = { Mode::Load, Mode::Save, Mode::Manage, Mode::Pool, Mode::Load, Mode::Save, Mode::Manage };

        closeDeck();
        editor.openPresets (item < kPresetItems ? session::LibraryKind::Preset : session::LibraryKind::Kit, kModes[item]);
        syncPresets();
    }

    void HardwareView::pressPresetMenu (juce::Point<float> basePos)
    {
        for (int i = 0; i < kNumItems; ++i)
            if (itemBounds (i).contains (basePos))
            {
                menuIndex = i;
                closeMenu (true);
                return;
            }

        if (! kBox.contains (basePos))
            closeMenu (false);
    }

    void HardwareView::drawPresetMenu (juce::Graphics& g) const
    {
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillRoundedRectangle (hw::kScreen.reduced (4.0f), 6.0f);
        g.setColour (hw::kMenuBlack);
        g.fillRect (kBox);
        g.setColour (colours::teal);
        g.drawRect (kBox.reduced (6.0f), 3.2f);

        const juce::String title ("PRESET / KIT");
        hw::pixelText (g, title, kBox.getCentreX() - hw::pixelWidth (title, 3.2f) / 2.0f, kBox.getY() + 20.0f, 3.2f);

        const auto header = [&] (const juce::String& name, int column)
        {
            const float left = columnLeft (column) + 7.0f, y = kBox.getY() + 57.0f;
            g.setColour (colours::teal.withAlpha (0.65f));
            hw::pixelText (g, name, left, y, 2.4f);
            const float x = left + hw::pixelWidth (name, 2.4f) + 12.0f;
            g.fillRect (x, y + 8.0f, columnLeft (column) + 225.0f - x, 1.6f);
        };

        header ("PRESET", 0);
        header ("KIT", 1);

        for (int i = 0; i < kNumItems; ++i)
        {
            const auto row = itemBounds (i);
            const bool chosen = i == menuIndex;

            if (chosen)
            {
                g.setColour (colours::teal);
                g.fillRoundedRectangle (row, 9.0f);
            }

            g.setColour (chosen ? hw::kMenuBlack : colours::teal);
            hw::pixelText (g, kNames[i], row.getX() + 49.0f, row.getY() + 4.5f, 3.2f);
        }
    }
}
