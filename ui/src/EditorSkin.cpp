#include "PluginEditor.h"
#include "PanelAssets.h"
#include "PanelRenderer.h"
#include "PluginProcessor.h"

#include <juce_gui_extra/juce_gui_extra.h> // juce::ColourSelector

// Menu SKIN : la couleur d'accent de l'interface (trigs, LED, graduations, repères), réglage de la
// machine, et l'aluminium de la façade, sombre ou clair. Le turquoise, le rouge et le logo ne changent pas.
namespace decatrack
{
    namespace
    {
        struct Preset
        {
            const char* name;
            juce::uint32 argb;
        };

        constexpr Preset kPresets[] {
            { "Violet", 0xff9b6cff }, // la couleur de départ (UserSettings)
            { "Amber", 0xffffab45 },  // la couleur d'origine du pack
            { "Blue", 0xff4da3ff },
            { "Green", 0xff8be04a },
            { "Pink", 0xffff5fa8 },
            { "Yellow", 0xffffd93d },
            { "White", 0xffe9e6de },
        };

        constexpr int kCustomItem = 1 + (int) std::size (kPresets);
        constexpr int kLightItem = kCustomItem + 1;

        // La palette libre, dans une bulle : la couleur s'applique et s'enregistre en la choisissant.
        class Palette final : public juce::Component,
                              private juce::ChangeListener
        {
        public:
            explicit Palette (std::function<void (juce::Colour)> onPick) : pick (std::move (onPick))
            {
                selector.setCurrentColour (ui::colours::accent, juce::dontSendNotification);
                selector.addChangeListener (this);
                addAndMakeVisible (selector);
                setSize (260, 300);
            }

            void resized() override { selector.setBounds (getLocalBounds()); }

        private:
            void changeListenerCallback (juce::ChangeBroadcaster*) override { pick (selector.getCurrentColour()); }

            juce::ColourSelector selector { juce::ColourSelector::showColourAtTop | juce::ColourSelector::editableColour
                                            | juce::ColourSelector::showColourspace };
            std::function<void (juce::Colour)> pick;
        };
    }

    void DecaTrackEditor::applySkin (juce::Colour colour)
    {
        ui::setAccent (colour);

        processor.getSettings().setAccentColour (ui::colours::accent.toString());
        repaintSkin();
    }

    void DecaTrackEditor::toggleLightMetal()
    {
        ui::setLightMetal (! ui::colours::lightMetal);
        processor.getSettings().setLightMetal (ui::colours::lightMetal);
        repaintSkin();
    }

    void DecaTrackEditor::repaintSkin()
    {
        repaint();

        for (auto* child : getChildren())
            child->repaint();
    }

    void DecaTrackEditor::showSkinMenu (juce::Rectangle<float> screenBounds)
    {
        juce::PopupMenu menu;
        menu.addSectionHeader ("SKIN");

        for (int i = 0; i < (int) std::size (kPresets); ++i)
        {
            const juce::Colour colour (kPresets[i].argb);
            juce::PopupMenu::Item item (kPresets[i].name);
            item.itemID = i + 1;
            item.colour = colour; // chaque nom écrit dans sa couleur
            item.isTicked = ui::colours::accent == colour;
            menu.addItem (std::move (item));
        }

        menu.addSeparator();
        menu.addItem (kCustomItem, "Custom colour...");
        menu.addSeparator();
        menu.addItem (kLightItem, "Light aluminium", true, ui::colours::lightMetal);

        const auto local = ui::toWindow (screenBounds, scale).toNearestInt();
        juce::Component::SafePointer<DecaTrackEditor> safe (this);

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (local)).withParentComponent (this),
                            [safe, local] (int item)
        {
            if (safe == nullptr || item == 0)
                return;

            if (item == kLightItem)
            {
                safe->toggleLightMetal();
                return;
            }

            if (item != kCustomItem)
            {
                safe->applySkin (juce::Colour (kPresets[item - 1].argb));
                return;
            }

            auto palette = std::make_unique<Palette> ([safe] (juce::Colour colour)
            {
                if (safe != nullptr)
                    safe->applySkin (colour);
            });
            juce::CallOutBox::launchAsynchronously (std::move (palette), local, safe.getComponent());
        });
    }
}
