#include "HardwareView.h"
#include "HardwarePresetGeometry.h"
#include "PluginEditor.h"
#include "grid/GridStyle.h"

#include <algorithm>

// Façade : souris et saisie du navigateur de presets et de kits.
namespace decatrack::ui
{
    namespace
    {
        using Browser = PresetBrowser;
        namespace at = hw::preset;

        bool listPanel (Browser::Panel panel) noexcept
        {
            return panel == Browser::Panel::Sort || panel == Browser::Panel::Ops || panel == Browser::Panel::Bank
                   || panel == Browser::Panel::CopyTo;
        }
    }

    HardwareView::Hit HardwareView::presetHit (juce::Point<float> p) const
    {
        const auto& state = *editor.presets;
        const auto panel = state.panel;

        if (listPanel (panel))
        {
            const auto box = at::panel (panel);

            for (int i = 0; i < (int) editor.presetEntries().size(); ++i)
                if (at::item (box, i).contains (p))
                    return { Zone::PresetItem, i };

            if (box.contains (p))
                return {};
        }
        else if (panel == Browser::Panel::Confirm)
        {
            if (at::kConfirmYes.contains (p))
                return { Zone::PresetOk };

            if (at::kConfirmNo.contains (p))
                return { Zone::PresetCancel };

            return {};
        }
        else if (panel == Browser::Panel::Name || panel == Browser::Panel::Tags || panel == Browser::Panel::Filter)
        {
            if (state.isPreset() && (panel != Browser::Panel::Name || state.saving))
                for (int tag = 0; tag < model::kNumPresetTags; ++tag)
                    if (at::chip (tag).contains (p))
                        return { Zone::PresetChip, tag };

            if (at::kDialogOk.contains (p))
                return { Zone::PresetOk };

            if (at::kDialogCancel.contains (p))
                return { Zone::PresetCancel };

            return {};
        }

        if (state.mode != Browser::Mode::Pool)
            for (int b = 0; b < session::kPresetBanks; ++b)
                if (at::bankTab (b).contains (p))
                    return { Zone::PresetBank, b };

        for (int line = 0; line < Browser::kRows; ++line)
            if (at::row (line).contains (p) && state.scroll + line < (int) state.rows.size())
                return { Zone::PresetRow, state.scroll + line };

        for (int i = 0; i < 5; ++i)
            if (at::footer (i).contains (p))
                return { Zone::PresetFooter, i };

        return { Zone::PresetBackground };
    }

    void HardwareView::pressPreset (const Hit& hit, const juce::MouseEvent& e)
    {
        auto& state = *editor.presets;
        const auto panel = state.panel;

        // Un clic à côté d'un panneau le ferme.
        if (listPanel (panel) && hit.zone != Zone::PresetItem && hit.zone != Zone::None)
        {
            editor.presetBack();
            return;
        }

        switch (hit.zone)
        {
            case Zone::PresetBank: editor.presetSetBank (hit.index); break;
            case Zone::PresetRow:
                editor.presetHighlight (hit.index);

                if (e.mods.isPopupMenu())
                    editor.openPresetPanel (Browser::Panel::Ops);
                else if (e.mods.isCommandDown() && state.picking())
                    editor.presetActivate();
                break;
            case Zone::PresetItem:
                state.panelIndex = hit.index;
                editor.pressPresetEntry (hit.index);
                break;
            case Zone::PresetChip:   editor.presetToggleTag (hit.index); break;
            case Zone::PresetOk:     editor.presetActivate(); break;
            case Zone::PresetCancel: editor.presetBack(); break;
            case Zone::PresetFooter:
                if (hit.index == 0)
                    editor.presetActivate();
                else if (hit.index == 2)
                    editor.openPresetPanel (Browser::Panel::Sort);
                else if (hit.index == 3)
                    editor.openPresetPanel (Browser::Panel::Ops);
                else if (hit.index == 4)
                    editor.closePresets();
                break;
            default: break;
        }

        syncPresets();
    }

    void HardwareView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
    {
        if (wheel.deltaY != 0.0f && (scrollSetExport (toBase (e.position), wheel.deltaY > 0.0f ? -3 : 3)
                                     || scrollOctaList (toBase (e.position), wheel.deltaY > 0.0f ? -2 : 2)))
            return;

        if (editor.presets->open && hw::kScreen.contains (toBase (e.position)) && wheel.deltaY != 0.0f)
            editor.presetScroll (wheel.deltaY > 0.0f ? -3 : 3);
    }

    void HardwareView::setUpPresetEntry()
    {
        presetEntry.onTextChange = [this]
        {
            auto& state = *editor.presets;

            if (state.panel == Browser::Panel::Search)
            {
                state.search = presetEntry.getText();
                editor.refreshPresets();
                editor.preloadPreview();
            }
            else
                state.name = presetEntry.getText();
        };
        presetEntry.onReturnKey = [this]
        {
            editor.presetActivate();
            syncPresets();
            editor.repaint();
        };
        presetEntry.onEscapeKey = [this]
        {
            editor.presetBack();
            syncPresets();
            editor.repaint();
        };
        addChildComponent (presetEntry);
    }

    // Montre ou cache la saisie du nom et de la recherche ; appelée après chaque geste et par le minuteur.
    void HardwareView::syncPresets()
    {
        auto& state = *editor.presets;

        if (state.open && deckOpen()) // mixer, slots ou éditeur de sample ouverts au clavier
            editor.closePresets();

        const bool naming = state.open && state.panel == Browser::Panel::Name;
        const bool searching = state.open && state.panel == Browser::Panel::Search;

        if (! naming && ! searching)
        {
            if (presetEntry.isVisible())
            {
                presetEntry.setVisible (false);
                editor.grabKeyboardFocus();
            }

            return;
        }

        const auto field = naming ? at::kNameField : at::kSearchField;
        presetEntry.setBounds (toWindow (field, scale()).toNearestInt());

        if (presetEntry.isVisible())
            return;

        styleEntry (presetEntry);
        presetEntry.setFont (grid::mono ((naming ? 18.0f : 13.0f) * scale(), true));
        presetEntry.setJustification (juce::Justification::centredLeft);
        presetEntry.setInputRestrictions (naming ? model::kMaxPresetNameLength : 40);
        presetEntry.setText (naming ? state.name : state.search, false);
        presetEntry.setVisible (true);
        presetEntry.grabKeyboardFocus();
        presetEntry.selectAll();
    }
}
