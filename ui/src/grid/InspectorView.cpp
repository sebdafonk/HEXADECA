#include "InspectorView.h"
#include "PluginEditor.h"

#include <decatrack/core/session/ControlMapping.h>

// Grand écran : les onglets et la ligne du pas, au-dessus des vues. Souris : InspectorInput.cpp.
namespace decatrack::ui
{
    InspectorView::InspectorView (DecaTrackEditor& owner, std::function<void (const juce::String&)> showHint)
        : editor (owner), setHint (std::move (showHint)), mergeId (2'000'000)
    {
        setMouseClickGrabsKeyboardFocus (false); // le clavier reste à l'éditeur
    }

    int InspectorView::shownTab() const
    {
        if (editor.page == session::kRecPage || editor.page == session::kRec2Page)
            return -1; // mode des trigs d'enregistrement : pas d'onglet allumé

        const int key = session::pageKey (editor.page);
        return key >= session::kFx1Page ? 3 : juce::jmax (0, key);
    }

    juce::Rectangle<float> InspectorView::tabKey (int tab) noexcept { return { 186.0f + (float) tab * 70.0f, 212.0f, 62.0f, 30.0f }; }

    juce::Rectangle<float> InspectorView::headerKey (Zone zone) noexcept
    {
        switch (zone)
        {
            case Zone::StepText:   return { 490.0f, 212.0f, 334.0f, 30.0f };
            case Zone::Trigless:   return { 830.0f, 212.0f, 56.0f, 30.0f };
            case Zone::OneShot:    return { 892.0f, 212.0f, 56.0f, 30.0f };
            case Zone::Slide:      return { 954.0f, 212.0f, 56.0f, 30.0f };
            case Zone::MicroEarly: return { 1016.0f, 212.0f, 40.0f, 30.0f };
            case Zone::CondPrev:   return { 1060.0f, 212.0f, 40.0f, 30.0f };
            case Zone::CondNext:   return { 1104.0f, 212.0f, 40.0f, 30.0f };
            case Zone::MicroLate:  return { 1148.0f, 212.0f, 40.0f, 30.0f };
            case Zone::Clear:      return { 1198.0f, 212.0f, 78.0f, 30.0f };
            case Zone::StripPrev:  return { 1134.0f, kChipTop, 34.0f, 30.0f };
            case Zone::StripNext:  return { 1170.0f, kChipTop, 34.0f, 30.0f };
            case Zone::StripDone:  return { 1208.0f, 212.0f, 68.0f, 30.0f };
            default:               return {};
        }
    }

    juce::Point<float> InspectorView::toBase (juce::Point<float> p) const noexcept
    {
        return p * (area().getWidth() / (float) juce::jmax (1, getWidth())) + area().getPosition();
    }

    InspectorView::Hit InspectorView::hitAt (juce::Point<float> p) const
    {
        for (int tab = 0; tab < 4; ++tab)
            if (tabKey (tab).contains (p))
                return { Zone::Tab, tab };

        if (strip() == Strip::Step)
        {
            for (const auto zone : { Zone::StepText, Zone::MicroEarly, Zone::CondPrev, Zone::CondNext, Zone::MicroLate, Zone::Clear, Zone::Slide,
                                     Zone::Trigless, Zone::OneShot })
                if (headerKey (zone).contains (p))
                    return { zone };
        }
        else
        {
            for (const auto zone : { Zone::StripPrev, Zone::StripNext, Zone::StripDone })
                if (headerKey (zone).contains (p))
                    return { zone };
        }

        return {};
    }
}
