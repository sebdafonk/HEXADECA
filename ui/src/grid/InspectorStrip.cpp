#include "InspectorView.h"
#include "GridStyle.h"
#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <decatrack/core/session/TrigEditing.h>

// Grand écran : la bande à droite des onglets. Au repos, le pas sélectionné (p-locks, condition,
// micro-timing) ; dans un mode de jeu, son invite et DONE (les touches du mode sont les pads).
namespace decatrack::ui
{
    using grid::lcd;
    using grid::mono;
    using grid::text;

    InspectorView::Strip InspectorView::strip() const
    {
        using Mode = DecaTrackEditor::StepMode;

        if (editor.delayControl())
            return Strip::Freeze;

        if (editor.inSceneMode())
            return Strip::Scene;

        if (editor.chaining())
            return Strip::Chain;

        if (editor.stepMode == Mode::Chrom)
            return Strip::Chrom;

        if (editor.stepMode == Mode::SlotPads)
            return Strip::Slot;

        return editor.stepMode == Mode::Slice ? Strip::Slice : Strip::Step;
    }

    void InspectorView::pressStrip (const Hit& hit)
    {
        using Mode = DecaTrackEditor::StepMode;
        const auto mode = strip();

        switch (hit.zone)
        {
            case Zone::StripPrev:
            case Zone::StripNext:
            {
                const int delta = hit.zone == Zone::StripNext ? 1 : -1;

                if (mode == Strip::Chrom)
                    editor.shiftOctave (delta);
                else if (mode == Strip::Slot)
                    editor.stepSlotPage (delta);
                else if (mode == Strip::Chain)
                    editor.viewedBank = juce::jlimit (0, model::kNumBanks - 1, editor.viewedBank + delta);
                else if (mode == Strip::Scene && delta < 0)
                    editor.clearSceneTrackLocks();
                break;
            }

            case Zone::StripDone:
                if (mode == Strip::Freeze)
                    editor.pressFreeze (true); // libère le verrou
                else
                    editor.setStepMode (Mode::Trig); // une chaîne en saisie est validée
                break;

            default:
                break;
        }
    }

    void InspectorView::drawStrip (juce::Graphics& g) const
    {
        const auto mode = strip();
        const auto prompt = headerKey (Zone::StepText).withWidth (710.0f); // l'invite du mode, à la place de l'aide des pas
        lcd (g, prompt);
        text (g, editor.modePrompt(), prompt.reduced (10, 0), mono (12.0f), colours::lcdInk, juce::Justification::centredLeft);

        const auto key = [&] (Zone zone, const juce::String& label, Icon icon)
        {
            drawKey (g, { ControlKind::Key, headerKey (zone), label, {}, -1, icon, zone == Zone::StripDone }, {});
        };

        if (mode == Strip::Chrom || mode == Strip::Chain || mode == Strip::Slot) // octave, bank ou page de slots
        {
            key (Zone::StripPrev, {}, Icon::Left);
            key (Zone::StripNext, {}, Icon::Right);
        }
        else if (mode == Strip::Scene)
            key (Zone::StripPrev, "DEL", Icon::None); // locks de la piste dans la scène (Suppr)

        key (Zone::StripDone, "DONE", Icon::None);
    }

    void InspectorView::drawStepInfo (juce::Graphics& g) const
    {
        const auto box = headerKey (Zone::StepText);
        const int step = editor.lockStep;
        lcd (g, box);

        if (step < 0)
        {
            text (g, "Right-click a step: p-locks, condition, micro-timing", box.reduced (10, 0), mono (12.0f),
                  colours::lcdInk.withAlpha (0.55f), juce::Justification::centredLeft);
            return;
        }

        const auto& data = editor.pattern().step (editor.selectedTrack, step);
        int others = 0; // autres pas sélectionnés (Ctrl + clic droit)
        editor.forEachStep (editor.moreSteps, [&others] (int) { ++others; });
        const float badgeWidth = others > 0 ? 100.0f : 66.0f;
        const juce::Rectangle<float> badge (box.getX() + 8.0f, box.getY() + 6.0f, badgeWidth, 18.0f);
        g.setColour (colours::teal);
        g.fillRect (badge);
        text (g, "LOCK " + juce::String (step + 1) + (others > 0 ? " +" + juce::String (others) : juce::String()), badge,
              mono (13.0f, true), grid::lcdBack);

        const auto details = data.hasTrig() ? juce::String (session::formatCondition (data.condition)) + "    "
                                                  + juce::String (session::formatMicroTiming (data.microTiming))
                                            : juce::String ("empty step: a knob adds a lock");
        text (g, details, box.withTrimmedLeft (badgeWidth + 20.0f), mono (13.0f), colours::lcdInk, juce::Justification::centredLeft);

        const auto key = [&] (Zone zone, const juce::String& label, Icon icon)
        {
            drawKey (g, { ControlKind::Key, headerKey (zone), label, {}, -1, icon, zone == Zone::Clear }, {});
        };

        key (Zone::MicroEarly, {}, Icon::Left);
        key (Zone::CondPrev, {}, Icon::Down);
        key (Zone::CondNext, {}, Icon::Up);
        key (Zone::MicroLate, {}, Icon::Right);
        key (Zone::Clear, "CLEAR", Icon::None);

        KeyLook slide;
        slide.light = colours::teal;
        slide.glow = data.slide ? 1.0f : 0.0f;
        drawKey (g, { ControlKind::Key, headerKey (Zone::Slide), "SLIDE", {}, -1 }, slide);

        const bool record = data.record && (editor.stepMode == DecaTrackEditor::StepMode::Record || data.trig != model::TrigType::Sample);
        KeyLook trigless, once;
        trigless.light = colours::trigless;
        trigless.glow = data.trig == model::TrigType::Trigless ? 1.0f : 0.0f;
        once.light = colours::oneShot;
        once.glow = (record ? data.isRecordOneShot() : data.isOneShot()) ? 1.0f : 0.0f;
        drawKey (g, { ControlKind::Key, headerKey (Zone::Trigless), "TLESS", {}, -1 }, trigless);
        drawKey (g, { ControlKind::Key, headerKey (Zone::OneShot), "1SHOT", {}, -1 }, once);
    }
}
