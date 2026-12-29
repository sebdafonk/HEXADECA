#include "HardwareView.h"
#include "HardwareGeometry.h"
#include "HardwarePixel.h"
#include "PluginEditor.h"
#include "SetExportJob.h"
#include "grid/GridStyle.h"

#include <decatrack/core/session/BankEditing.h>

// Façade : les menus TRIG MODE et PART, fenêtres vert sur noir posées sur l'écran, en lettres à
// pixels ; les icônes des modes et le clavier de la touche CHROM sont dessinés de la même façon.
// TRIG MODE : Maj + haut / bas ouvre et fait défiler, le mode s'applique quand Maj est relâchée.
namespace decatrack::ui
{
    namespace
    {
        constexpr float kWidth = 352.0f, kPitch = 34.0f, kFirst = 64.0f;
        const juce::Point<float> kCentre = hw::kScreen.getCentre(); // les menus tiennent dans l'écran
        const juce::Colour kBlack = hw::kMenuBlack;

        constexpr const char* kModeNames[] = { "TRACKS", "VELOCITIES", "RETRIGS", "SLICE", "SLOT" };
        constexpr const char* kPartNames[] = { "PART 1", "PART 2", "PART 3", "PART 4" };
        constexpr const char* kDigits[] = { "1", "2", "3", "4" };

        // Icônes 11 x 7, une ligne par rangée.
        constexpr const char* kModeIcons[][7] = {
            { "11111111111", "00000000000", "00000000000", "11111111111", "00000000000", "00000000000", "11111111111" },
            { "00000000011", "00000000011", "00000011011", "00000011011", "00011011011", "00011011011", "11011011011" },
            { "00100000000", "01110000000", "11111000000", "11011011011", "11111011011", "01110000000", "00100000000" },
            { "00000100000", "01000000010", "01010101010", "11110101111", "01010101010", "01000000010", "00000100000" },
            { "11111011111", "11111010001", "11111011111", "00000000000", "11111011111", "10001010001", "11111011111" }
        };

        // Clavier : quatre touches blanches, deux noires.
        constexpr const char* kPiano[] = { "11111111111111111", "10011101110001001", "10011101110001001",
                                           "10011101110001001", "10011101110001001", "10001000100010001",
                                           "10001000100010001", "10001000100010001", "11111111111111111" };

        template <std::size_t Rows>
        void bitmap (juce::Graphics& g, const char* const (&rows)[Rows], float x, float y, float size)
        {
            for (std::size_t row = 0; row < Rows; ++row)
                for (int column = 0; rows[row][column] != 0; ++column)
                    if (rows[row][column] == '1')
                        g.fillRect (x + size * (float) column, y + size * (float) row, size, size);
        }

        juce::Rectangle<float> menuBounds (int items)
        {
            return juce::Rectangle<float> (kWidth, 100.0f + kPitch * (float) items).withCentre (kCentre);
        }

        juce::Rectangle<float> itemBounds (int items, int index)
        {
            const auto box = menuBounds (items);
            return { box.getX() + 27.2f, box.getY() + kFirst - 6.4f + kPitch * (float) index, box.getWidth() - 54.4f, 32.0f };
        }
    }

    juce::String HardwareView::modeName (int mode) { return kModeNames[juce::jlimit (0, DecaTrackEditor::kNumTrigModes - 1, mode)]; }

    void HardwareView::drawModeIcon (juce::Graphics& g, int mode, float x, float y, float size)
    {
        bitmap (g, kModeIcons[juce::jlimit (0, DecaTrackEditor::kNumTrigModes - 1, mode)], x, y, size);
    }

    void HardwareView::drawPiano (juce::Graphics& g, juce::Rectangle<float> area, float size)
    {
        bitmap (g, kPiano, area.getCentreX() - 8.5f * size, area.getCentreY() - 4.5f * size, size);
    }

    int HardwareView::menuItems() const
    {
        return menu == Menu::TrigMode  ? DecaTrackEditor::kNumTrigModes
               : menu == Menu::PresetKit ? presetMenuItems()
                                         : model::kPartsPerBank;
    }

    void HardwareView::openMenu (Menu which, bool held)
    {
        menu = which;
        menuHeld = held;
        menuIndex = which == Menu::TrigMode  ? juce::jmax (0, editor.trigMode())
                    : which == Menu::PresetKit ? 0
                                               : editor.pattern().partIndex;
        repaint();
    }

    void HardwareView::closeMenu (bool apply)
    {
        const auto closed = menu;
        menu = Menu::None;

        if (apply && closed == Menu::TrigMode)
            editor.applyTrigMode (menuIndex);
        else if (apply && closed == Menu::Part)
            editor.choosePart (menuIndex);
        else if (apply && closed == Menu::PresetKit)
            choosePresetMenu (menuIndex);

        repaint();
    }

    void HardwareView::pressMenu (juce::Point<float> basePos)
    {
        if (menu == Menu::PresetKit)
        {
            pressPresetMenu (basePos);
            return;
        }

        for (int i = 0; i < menuItems(); ++i)
        {
            if (! itemBounds (menuItems(), i).contains (basePos))
                continue;

            menuIndex = i;
            closeMenu (true);
            return;
        }

        if (! menuBounds (menuItems()).contains (basePos))
            closeMenu (false);
    }

    bool HardwareView::handleMenuKey (const juce::KeyPress& key)
    {
        if (handleOctaKey (key))
            return true;

        // Rapport de l'export du Set : Échap ou Entrée le ferment (pas pendant l'écriture).
        if (setExportShown() && editor.setExport->finished()
            && (key.getKeyCode() == juce::KeyPress::escapeKey || key.getKeyCode() == juce::KeyPress::returnKey))
        {
            editor.closeSetExport();
            return true;
        }

        const auto mods = key.getModifiers();
        const int code = key.getKeyCode();

        if (mods.isCommandDown() || mods.isCtrlDown() || mods.isAltDown())
            return false;

        const bool vertical = code == juce::KeyPress::upKey || code == juce::KeyPress::downKey;

        // PRESET / KIT : L ouvre et referme la fenêtre, les flèches la parcourent.
        if (code == 'L' && ! mods.isShiftDown() && menu == Menu::None && ! editor.presets->open)
        {
            openMenu (Menu::PresetKit, false);
            return true;
        }

        if (menu == Menu::PresetKit)
        {
            if (vertical)
                menuIndex = (menuIndex + (code == juce::KeyPress::downKey ? 1 : -1) + menuItems()) % menuItems();
            else if (code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey)
                stepPresetColumn();
            else if (code == juce::KeyPress::returnKey)
                closeMenu (true);
            else if (code == juce::KeyPress::escapeKey || code == 'L')
                closeMenu (false);

            return true; // les autres touches attendent
        }

        if (vertical && (mods.isShiftDown() || menu != Menu::None))
        {
            const int delta = code == juce::KeyPress::downKey ? 1 : -1;

            if (menu == Menu::Part && ! mods.isShiftDown())
            {
                if (! menuHeld) // P tenu : les chiffres choisissent
                    menuIndex = (menuIndex + delta + menuItems()) % menuItems();

                return true;
            }

            if (menu != Menu::TrigMode)
                openMenu (Menu::TrigMode, mods.isShiftDown());

            menuHeld = menuHeld || mods.isShiftDown(); // ouvert à la souris puis Maj + flèche : Maj applique
            menuIndex = (menuIndex + delta + menuItems()) % menuItems();
            return true;
        }

        if (code == 'P') // le menu des parts, tant que P est tenu
        {
            if (menu != Menu::Part)
                openMenu (Menu::Part, true);

            return true;
        }

        if (menu != Menu::None && code == juce::KeyPress::escapeKey)
        {
            closeMenu (false);
            return true;
        }

        if (menu != Menu::None && code == juce::KeyPress::returnKey)
        {
            closeMenu (true);
            return true;
        }

        return false;
    }

    bool HardwareView::pollMenu()
    {
        if (menu == Menu::Part && menuHeld)
        {
            if (! juce::KeyPress::isKeyCurrentlyDown ('P'))
            {
                closeMenu (false);
                return true;
            }

            if (menuIndex != editor.pattern().partIndex) // P + chiffre
            {
                menuIndex = editor.pattern().partIndex;
                return true;
            }
        }

        if (menu == Menu::TrigMode && menuHeld && ! juce::ModifierKeys::getCurrentModifiersRealtime().isShiftDown())
        {
            closeMenu (true);
            return true;
        }

        return false;
    }

    void HardwareView::drawMenu (juce::Graphics& g) const
    {
        if (menu == Menu::None)
            return;

        if (menu == Menu::PresetKit)
        {
            drawPresetMenu (g);
            return;
        }

        const bool modes = menu == Menu::TrigMode;
        const int items = menuItems();
        const auto box = menuBounds (items);

        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillRoundedRectangle (hw::kScreen.reduced (4.0f), 6.0f);
        g.setColour (kBlack);
        g.fillRect (box);
        g.setColour (colours::teal);
        g.drawRect (box.reduced (6.4f), 3.2f);

        const juce::String title (modes ? "TRIG MODE" : "PART");
        hw::pixelText (g, title, box.getCentreX() - (6.0f * (float) title.length() - 1.0f) * 2.0f, box.getY() + 18.0f, 4.0f);

        for (int i = 0; i < items; ++i)
        {
            const auto row = itemBounds (items, i);
            const bool chosen = i == menuIndex;

            if (chosen)
            {
                g.setColour (colours::teal);
                g.fillRoundedRectangle (row, 9.0f);
            }

            g.setColour (chosen ? kBlack : colours::teal);
            const float y = row.getY() + 5.0f;

            if (modes)
                drawModeIcon (g, i, box.getX() + 43.2f, y, 3.2f);
            else
                hw::pixelText (g, kDigits[i], box.getX() + 49.6f, y, 3.2f);

            const bool modified = ! modes && session::partModified (editor.project, editor.editRef().bank, i);
            hw::pixelText (g, modes ? kModeNames[i] : kPartNames[i], box.getX() + 99.2f, y, 3.2f);

            if (modified) // part modifiée depuis son dernier SAVE
                g.fillEllipse (box.getX() + 99.2f + 6.0f * 3.2f * 6.0f + 6.0f, y + 2.0f, 7.0f, 7.0f);
        }

        const auto footer = ! modes      ? "P + 1 ... 4  or click"
                            : menuHeld ? "Release Shift to apply"
                                       : "Click a mode";
        grid::text (g, footer, box.withTrimmedTop (box.getHeight() - 30.0f).withHeight (18.0f), grid::font (11.0f),
                    colours::teal.withAlpha (0.65f));
    }
}
