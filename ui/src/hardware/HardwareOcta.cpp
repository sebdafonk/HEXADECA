#include "HardwareView.h"
#include "HardwareOctaGeometry.h"
#include "PluginEditor.h"

#include <decatrack/core/session/ControlMapping.h>

// Mode « Octatrack behaviour » sur la façade : ouverture de la liste des pistes non conformes et du choix
// de la machine, souris et clavier. Dessin : HardwareOctaPaint.cpp.
namespace decatrack::ui
{
    // ---- Ouverture et fermeture --------------------------------------------------------------------

    void HardwareView::showOctaListIfNeeded()
    {
        if (! session::octaViolations (editor.project).empty())
            openOctaList();
    }

    void HardwareView::openOctaList()
    {
        closeDeck();

        if (editor.presets->open)
            editor.closePresets();

        closeEntry (false);
        machinePanel = false;
        octaList = true;
        octaRow = octaScroll = 0;
        repaint();
    }

    void HardwareView::closeOcta()
    {
        octaList = machinePanel = false;
        repaint();
    }

    void HardwareView::showMachinePanel()
    {
        closeEntry (false);
        octaList = false;
        machinePanel = true;
        panelTrack = editor.selectedTrack;
        panelPage = editor.page;
        repaint();
    }

    bool HardwareView::machinePanelShown() const
    {
        return machinePanel && editor.project.octatrack && panelTrack == editor.selectedTrack && panelPage == editor.page
               && ! deckOpen() && ! editor.presets->open;
    }

    // Appelée par syncDeck : le mode quitté (undo), une autre piste, une autre page ou le grand écran les ferment.
    void HardwareView::syncOcta()
    {
        if (machinePanel && ! machinePanelShown())
        {
            machinePanel = false;
            repaint();
        }

        if (octaList && (! editor.project.octatrack || deckOpen() || editor.presets->open))
        {
            octaList = false;
            repaint();
        }
    }

    // ---- Souris et clavier -------------------------------------------------------------------------

    std::optional<HardwareView::Hit> HardwareView::octaHit (juce::Point<float> p) const
    {
        if (! editor.project.octatrack)
            return std::nullopt;

        if (hw::kOctaBadge.contains (p))
            return Hit { Zone::OctaBadge };

        if ((! octaList && ! machinePanelShown()) || ! hw::kScreen.contains (p) || p.y < hw::kOctaPanelTop)
            return std::nullopt;

        if (octaList)
        {
            for (int row = 0; row < hw::kOctaRows; ++row)
                if (hw::octaRow (row).contains (p))
                    return Hit { Zone::OctaRow, row };

            if (hw::kOctaGoTo.contains (p))
                return Hit { Zone::OctaGoTo };

            if (hw::kOctaDone.contains (p))
                return Hit { Zone::OctaDone };
        }
        else
        {
            for (int i = 0; i < hw::kMachineBoxes; ++i)
                if (hw::machineBox (i).contains (p))
                    return Hit { Zone::MachineBox, i };
        }

        return Hit { Zone::OctaBack };
    }

    juce::Rectangle<float> HardwareView::octaBounds (const Hit& hit)
    {
        switch (hit.zone)
        {
            case Zone::OctaBadge:  return hw::kOctaBadge;
            case Zone::OctaRow:    return hw::octaRow (hit.index);
            case Zone::OctaGoTo:   return hw::kOctaGoTo;
            case Zone::OctaDone:   return hw::kOctaDone;
            case Zone::MachineBox: return hw::machineBox (hit.index);
            default:               return {};
        }
    }

    void HardwareView::pressOcta (const Hit& hit)
    {
        const auto found = session::octaViolations (editor.project);

        switch (hit.zone)
        {
            case Zone::OctaBadge:
                if (found.empty())
                    editor.showMessage ("OCTATRACK MODE : all tracks compliant");
                else if (octaList)
                    closeOcta();
                else
                    openOctaList();
                break;

            case Zone::OctaRow:
                if (octaScroll + hit.index < (int) found.size())
                    octaRow = octaScroll + hit.index;
                break;

            case Zone::OctaGoTo: goToRow(); break;
            case Zone::OctaDone: closeOcta(); break;

            case Zone::MachineBox:
            {
                const auto machine = static_cast<model::MachineType> (hit.index);
                const bool allowed = editor.project.allowsMachine (editor.selectedTrack, machine);
                editor.chooseMachine (machine); // refusée : message, le choix reste ouvert

                if (allowed)
                    closeOcta();
                break;
            }

            case Zone::OctaBack:
                if (machinePanel)
                    closeOcta();
                break;

            default: break;
        }
    }

    void HardwareView::goToRow()
    {
        const auto found = session::octaViolations (editor.project);

        if (octaRow < 0 || octaRow >= (int) found.size())
            return;

        const auto violation = found[(size_t) octaRow];
        closeOcta();
        editor.goToViolation (violation);

        if (editor.selectedTrack == violation.track && editor.page == session::kSrcSetupPage)
            showMachinePanel(); // la machine permise est à un clic
    }

    bool HardwareView::scrollOctaList (juce::Point<float> p, int rows)
    {
        if (! octaList || ! hw::kScreen.contains (p))
            return false;

        const int count = (int) session::octaViolations (editor.project).size();
        octaScroll = juce::jlimit (0, juce::jmax (0, count - hw::kOctaRows), octaScroll + rows);
        repaint();
        return true;
    }

    bool HardwareView::handleOctaKey (const juce::KeyPress& key)
    {
        if (! octaList && ! machinePanelShown())
            return false;

        const int code = key.getKeyCode();

        if (code == juce::KeyPress::escapeKey)
        {
            closeOcta();
            return true;
        }

        if (! octaList || key.getModifiers().isAnyModifierKeyDown())
            return false;

        if (code == juce::KeyPress::returnKey)
        {
            goToRow();
            return true;
        }

        if (code != juce::KeyPress::upKey && code != juce::KeyPress::downKey)
            return false;

        const int count = (int) session::octaViolations (editor.project).size();
        octaRow = juce::jlimit (0, juce::jmax (0, count - 1), octaRow + (code == juce::KeyPress::upKey ? -1 : 1));
        octaScroll = juce::jlimit (juce::jmax (0, octaRow - hw::kOctaRows + 1), juce::jmax (0, octaRow), octaScroll);
        repaint();
        return true;
    }
}
