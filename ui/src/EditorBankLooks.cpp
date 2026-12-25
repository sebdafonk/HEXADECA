#include "PluginEditor.h"

#include <algorithm>

// Saisie d'une chaîne (module 2.8) : couleurs des 16 patterns, et invite du mode en cours.
namespace decatrack
{
    namespace
    {
        juce::String text (const std::string& s) { return juce::String (s); }

        constexpr int kChainShown = 6; // entrées d'une chaîne visibles sur la ligne d'état
    }

    void DecaTrackEditor::chainKeyLook (int key, ui::KeyLook& look) const
    {
        const int id = model::patternId (viewedBank, key);
        const auto& playingChain = project.selection.chain;

        if (std::find (chainDraft.begin(), chainDraft.end(), id) != chainDraft.end())
            look.glow = 1.0f; // violet : dans la chaîne en saisie
        else if (session::patternHasTrigs (project, id))
        {
            look.light = ui::colours::teal;
            look.glow = 0.45f;
        }

        look.selected = chainDraft.empty() && std::find (playingChain.begin(), playingChain.end(), id) != playingChain.end();
        look.playhead = id == shownPattern;
    }

    // Violet : la bank prise, ou le pattern choisi (clignotant tant qu'il attend) ; turquoise : avec des
    // trigs ; contour : ce qui joue.
    void DecaTrackEditor::pickKeyLook (int key, ui::KeyLook& look, juce::String& label) const
    {
        const bool banks = stepMode == StepMode::PickBank;
        const int id = model::patternId (viewedBank, key);
        const bool chosen = banks ? key == viewedBank : id == project.selection.pattern;
        label = banks ? text (session::bankName (key)) : juce::String (key + 1);
        look.playhead = banks ? key == model::bankOfId (shownPattern) : id == shownPattern;

        if (chosen)
            look.glow = ! banks && changePending && (blinkTicks / 8) % 2 != 0 ? 0.0f : 1.0f;
        else if (banks ? session::bankHasTrigs (project, key) : session::patternHasTrigs (project, id))
        {
            look.light = ui::colours::teal;
            look.glow = 0.45f;
        }
    }

    juce::String DecaTrackEditor::modePrompt() const
    {
        const auto bank = text (session::bankName (viewedBank));

        if (gridRecord && inPlayMode() && lockStep < 0) // REC : les pads sont des pas
            return "REC : pads enter steps  -  right-click one, then play it";

        if (! gridRecord && stepMode == StepMode::Record)
            return "R.TRIG : REC to enter record trigs";

        switch (stepMode)
        {
            case StepMode::Chain:  return chainDraft.empty() ? "CHAIN bank " + bank + " : choose"
                                                             : "CHAIN " + text (session::formatChain (chainDraft, kChainShown));
            case StepMode::Scene:  return scenePrompt();
            case StepMode::Record: return lockStep < 0 ? "REC TRIG : steps" : juce::String();
            case StepMode::Chrom:  return lockStep >= 0 ? juce::String()
                                          : trackScale() > 0 ? "CHROM : " + scaleName() + " (folded)"
                                                             : juce::String ("CHROM : semitones  -  right-click CHROM: scale");
            case StepMode::Slice:  return lockStep < 0 ? "SLICE : play" : juce::String();
            case StepMode::Slots:  return lockStep >= 0 ? juce::String()
                                          : juce::String (currentListStreamed() ? "SLOTS STATIC" : "SLOTS FLEX");
            case StepMode::SlotPads: return lockStep >= 0 ? juce::String()
                                          : juce::String (currentListStreamed() ? "SLOT STATIC : play" : "SLOT FLEX : play");
            case StepMode::PickPattern: return "PTN bank " + bank + " : press a pad (1 - 16)";
            case StepMode::PickBank:    return "BANK " + bank + " : press a pad (A - P), then PTN";
            case StepMode::Velocities: return lockStep >= 0 ? juce::String() : juce::String ("VELOCITIES : play");
            case StepMode::Retrigs:    return lockStep >= 0 ? juce::String() : juce::String ("RETRIGS : hold a pad");
            case StepMode::Trig:   break;
        }

        return {};
    }
}
