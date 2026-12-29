#include "HardwareView.h"
#include "HardwareGeometry.h"
#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "grid/GridStyle.h"

#include <decatrack/core/session/ControlMapping.h>
#include <decatrack/core/session/PatternEditing.h>
#include <decatrack/core/session/SceneEditing.h>
#include <decatrack/core/session/TrigEditing.h>

// Façade matérielle : l'écran central (piste, sous-pages, 16 pistes, forme d'onde ou LFO, réglages de
// la page, pas sélectionné ou scènes).
namespace decatrack::ui
{
    using grid::font;
    using grid::lcd;
    using grid::mono;
    using grid::text;

    void HardwareView::drawScreen (juce::Graphics& g) const
    {
        lcd (g, hw::kScreen);
        const auto ink = colours::lcdInk;
        const auto& info = editor.makeScreenInfo();
        const auto ref = editor.editRef();

        drawMemory (g, hw::kMemory);

        // En-tête : piste à gauche, sous-pages au milieu, pattern et tempo à droite.
        text (g, "T" + juce::String (editor.selectedTrack + 1) + (editor.lockStep >= 0 ? "  P" + juce::String (editor.lockStep + 1) : juce::String())
                     + (editor.inSceneMode() ? juce::String ("  SCENE ") + (editor.sceneSide == 0 ? "A" : "B") : juce::String()),
              hw::kHeader, mono (13.0f, true), editor.inSceneMode() || editor.lockStep >= 0 ? colours::accent : ink,
              juce::Justification::centredLeft);
        text (g, juce::String (session::patternName (editor.shownPattern)) + "  " + juce::String (editor.shownTempo(), 1),
              hw::kHeader, mono (13.0f, true), colours::teal, juce::Justification::centredRight);

        const auto list = subPages();

        for (size_t i = 0; i < list.size(); ++i)
        {
            const auto tab = boundsOf ({ Zone::SubPage, (int) i });
            const bool current = list[i].page == editor.page;

            if (current)
            {
                g.setColour (colours::accent);
                g.fillRoundedRectangle (tab, 3.0f);
            }
            else
            {
                g.setColour (colours::accent.withAlpha (0.35f));
                g.drawRoundedRectangle (tab, 3.0f, 1.0f);
            }

            text (g, list[i].name, tab, mono (11.0f, true), current ? grid::lcdBack : colours::accent);
        }

        drawStrip (g);

        // Mode Octatrack : la liste des pistes non conformes, ou le choix de la machine.
        if (octaList)
        {
            drawOctaList (g);
            return;
        }

        if (machinePanelShown())
        {
            drawMachinePanel (g);
            return;
        }

        // Graphe : marches ou forme d'un LFO, sinon la forme d'onde sur les pages SRC.
        const bool lfo = ! info.lfoShape.empty();
        const bool source = session::pageKey (editor.page) == session::kSrcPage;

        if (lfo)
            drawLfoShape (g, hw::kGraph, info);
        else if (info.midi)
            drawMidiGraph (g, info);
        else if (source && info.liveTitle.isNotEmpty())
        {
            text (g, info.liveTitle, hw::kGraph.withHeight (24.0f), mono (16.0f, true), info.liveRecording ? colours::red : ink);

            if (info.liveWave)
            {
                juce::String row;

                for (int i = 0; i < juce::jmin (2, info.liveLines.size()); ++i)
                    row << (i > 0 ? "   " : "") << info.liveLines[i];

                text (g, row, hw::kGraph.withTrimmedTop (26.0f).withHeight (16.0f), mono (11.0f), ink, juce::Justification::centredLeft);
                drawLiveWave (g, hw::kGraph.withTrimmedTop (46.0f), info);
            }
            else
            for (int i = 0; i < info.liveLines.size(); ++i)
                text (g, info.liveLines[i], hw::kGraph.withTrimmedTop (30.0f + 18.0f * (float) i).withHeight (18.0f), mono (12.0f), ink);
        }
        else if (source && ! info.overview.empty())
        {
            const auto area = hw::kGraph.withTrimmedTop (16.0f);
            text (g, info.slotText + "  " + info.fileName, hw::kGraph.withHeight (14.0f).withTrimmedRight (180.0f), mono (11.0f, true), ink,
                  juce::Justification::centredLeft);
            g.setColour (colours::accent.withAlpha (0.18f));
            g.fillRect (area.withX (area.getX() + info.start * area.getWidth()).withWidth (info.length * area.getWidth()));
            g.setColour (colours::accent);
            const float step = area.getWidth() / (float) info.overview.size();

            for (size_t i = 0; i < info.overview.size(); ++i)
            {
                const float h = juce::jmax (1.0f, info.overview[i] * area.getHeight());
                g.fillRect (area.getX() + step * (float) i, area.getCentreY() - h / 2.0f, juce::jmax (1.0f, step - 0.5f), h);
            }

            drawSliceMarks (g, area, info);
            drawPlayheads (g, area, info);
        }
        else if (source)
        {
            text (g, info.slotText, hw::kGraph.withHeight (20.0f).translated (0.0f, 30.0f), mono (14.0f, true), ink);
            text (g, info.sampleState, hw::kGraph.withHeight (20.0f).translated (0.0f, 54.0f), mono (12.0f), ink);
        }

        if (sampleButtons())
            for (const auto& [zone, label] : { std::pair { Zone::ScreenSlots, "SLOTS" }, std::pair { Zone::ScreenLoad, "LOAD" },
                                               std::pair { Zone::ScreenEdit, "EDIT" } })
                screenButton (g, zone, label);

        if (pickupButtons())
            screenButton (g, Zone::ScreenMonitor, editor.sound (editor.selectedTrack).param (model::ParamId::LoopMonitor) >= 1.5f ? "MON OFF" : "MON ON",
                          editor.sound (editor.selectedTrack).param (model::ParamId::LoopMonitor) < 1.5f);

        bool anyParam = false;

        for (const bool active : info.active)
            anyParam = anyParam || active;

        if (! anyParam && session::pageKey (editor.page) >= session::kFx1Page) // slot sans effet
            text (g, juce::String ("No effect  -  click FX") + (session::pageKey (editor.page) == session::kFx1Page ? "1" : "2")
                         + " again to choose one",
                  hw::kGraph.withHeight (20.0f).translated (0.0f, 46.0f), mono (13.0f), ink);

        drawCells (g, info);
        drawFooter (g);
    }

    // Machine MIDI : l'accord, l'arpégiateur et sa séquence (clic : pas on / off, glisser : décalage), les contrôles.
    void HardwareView::drawMidiGraph (juce::Graphics& g, const ScreenInfo& info) const
    {
        const auto ink = colours::lcdInk;
        const auto area = hw::kGraph;
        const int shown = editor.shownPage();
        const auto line = [&] (const juce::String& s, int row, bool bold = false)
        {
            text (g, s, area.withTrimmedTop (26.0f * (float) row).withHeight (22.0f), mono (bold ? 14.0f : 12.0f, bold), ink,
                  juce::Justification::centredLeft);
        };

        if (shown == session::kMidiArpSetupPage)
        {
            line ("ARP SETUP  LEN " + juce::String (info.arpLength) + "   SCALE " + info.scaleText + "   click: on / off, drag: offset", 0, true);
            const auto steps = area.withTrimmedTop (24.0f);
            const float cell = steps.getWidth() / 16.0f;
            g.setColour (ink.withAlpha (0.25f));
            g.drawHorizontalLine ((int) steps.getCentreY(), steps.getX(), steps.getRight());

            for (int i = 0; i < 16; ++i)
            {
                const bool inside = i < info.arpLength, on = (info.arpMask >> i & 1u) != 0;
                const float offset = juce::jlimit (-24, 24, info.arpOffsets[(size_t) i]) / 24.0f * (steps.getHeight() * 0.5f);
                g.setColour (ink.withAlpha (inside ? (on ? 0.9f : 0.18f) : 0.07f));
                g.fillRect (steps.getX() + (float) i * cell + 2.0f, offset >= 0.0f ? steps.getCentreY() - offset : steps.getCentreY(),
                            cell - 4.0f, juce::jmax (3.0f, std::abs (offset)));
            }

            return;
        }

        if (shown == session::kMidiNotePage)
        {
            juce::String chord;

            for (const int n : info.chord)
                chord << (chord.isEmpty() ? "" : "  ") << juce::String (session::formatParam (model::ParamId::MidiNote, (float) n));

            line (info.slotText, 0, true);
            line ("NOTE  " + chord, 1);
            drawChordKeyboard (g, area.withTrimmedTop (56.0f), info.chord);
        }
        else if (shown == session::kMidiArpPage)
        {
            line ("ARP  " + info.arpText, 0, true);
            line ("Click ARP again (SETUP): the 16 steps", 1);
        }
        else if (shown == session::kMidiSetupPage)
        {
            line ("NOTE SETUP  " + info.midiChannel, 0, true);
            line ("BANK / SBNK / PROG: sent when the part changes", 1);
        }
        else if (shown >= session::kMidiCtrl1Page)
        {
            const bool setup = shown >= session::kMidiCtrl1SetupPage;
            const int slot = setup ? shown - session::kMidiCtrl1SetupPage : shown - session::kMidiCtrl1Page;
            line ("CTRL" + juce::String (slot + 1) + (setup ? " SETUP  CC numbers" : "  " + info.midiChannel), 0, true);
            line (setup ? "Click CTRL again to come back" : "OFF: nothing is sent. Click CTRL again for the CC numbers", 1);
        }
    }

    void HardwareView::drawMemory (juce::Graphics& g, juce::Rectangle<float> line) const
    {
        const auto& engine = editor.processor.getEngine();
        const double samples = (double) engine.sampleBytes(), record = (double) engine.recordBytes();
        const double budget = (double) engine.sampleBudgetBytes();
        const double used = samples + record;
        const float fill = budget > 0.0 ? (float) juce::jlimit (0.0, 1.0, used / budget) : 0.0f;

        // Mo avec une décimale sous 100 Mo.
        const auto size = [] (double bytes)
        {
            const double mb = bytes / (1024.0 * 1024.0);
            return (mb < 100.0 ? juce::String (mb, 1) : juce::String (juce::roundToInt (mb))) + " MB";
        };

        const auto colour = fill < 0.75f ? colours::teal : fill < 0.9f ? colours::accent : colours::red;
        text (g, "RAM " + size (used) + "  (samples " + size (samples) + " + rec " + size (record) + ")",
              line.withWidth (330.0f), mono (11.0f, true), colours::lcdInk, juce::Justification::centredLeft);
        const auto bar = line.withTrimmedLeft (340.0f).withTrimmedRight (110.0f).withSizeKeepingCentre (line.getWidth() - 450.0f, 7.0f);
        g.setColour (colour.withAlpha (0.25f));
        g.fillRect (bar);
        g.setColour (colour);
        g.fillRect (bar.withWidth (juce::jmax (fill > 0.0f ? 2.0f : 0.0f, bar.getWidth() * fill)));
        text (g, "FREE " + size (juce::jmax (0.0, budget - used)), line.withTrimmedLeft (line.getWidth() - 104.0f), mono (11.0f, true),
              colour, juce::Justification::centredRight);
    }

    void HardwareView::screenButton (juce::Graphics& g, Zone zone, const juce::String& label, bool on) const
    {
        const auto r = boundsOf ({ zone });
        g.setColour (on ? colours::accent : colours::accent.withAlpha (0.35f));

        if (on)
            g.fillRoundedRectangle (r, 3.0f);
        else
            g.drawRoundedRectangle (r, 3.0f, 1.0f);

        text (g, label, r, mono (11.0f, true), on ? grid::lcdBack : colours::accent);
    }

    void HardwareView::drawCells (juce::Graphics& g, const ScreenInfo& info) const
    {
        const auto lockColour = editor.inSceneMode() ? colours::accent : colours::teal;

        // letter : celle de l'encodeur physique (A..F), vide pour SEND et HCUT qui n'en ont pas.
        const auto draw = [&] (juce::Rectangle<float> cell, const juce::String& letter, const juce::String& name,
                               const juce::String& value, float position, bool locked, bool signedValue)
        {
            if (locked)
            {
                g.setColour (lockColour.withAlpha (0.22f));
                g.fillRoundedRectangle (cell, 3.0f);
                g.setColour (lockColour);
                g.drawRoundedRectangle (cell, 3.0f, 1.0f);
            }

                // Comme l'encodeur dessous : la lettre et le nom, la valeur, puis sa position.
            auto inner = cell.reduced (5.0f, 2.0f);
            auto head = inner.removeFromTop (15.0f);
            const auto nameFont = mono (12.0f, true);
            const float nameWidth = juce::jmin (juce::GlyphArrangement::getStringWidth (nameFont, name) + 4.0f, head.getWidth() - 20.0f);
            const float badgeWidth = letter.isNotEmpty() ? 19.0f : 0.0f;
            auto title = head.withSizeKeepingCentre (nameWidth + badgeWidth, head.getHeight());

            if (letter.isNotEmpty())
            {
                const auto badge = title.removeFromLeft (head.getHeight()).reduced (0.5f);
                title.removeFromLeft (4.0f);
                g.setColour (colours::accent.withAlpha (0.28f));
                g.fillEllipse (badge);
                text (g, letter, badge, mono (10.0f, true), colours::lcdInk);
            }

            text (g, name, title, nameFont, colours::accent.darker (0.15f), juce::Justification::centredLeft);
            text (g, value, inner.removeFromTop (19.0f), mono (15.0f, true), colours::lcdInk);

            // Un réglage symétrique part du milieu.
            const auto bar = inner.withSizeKeepingCentre (juce::jmin (96.0f, inner.getWidth()), 3.0f);
            const float at = juce::jlimit (0.0f, 1.0f, position);
            const float from = signedValue ? 0.5f : 0.0f;
            g.setColour (colours::accent.withAlpha (0.2f));
            g.fillRect (bar);
            g.setColour (locked ? lockColour : colours::accent);
            g.fillRect (bar.getX() + bar.getWidth() * juce::jmin (from, at), bar.getY(),
                        juce::jmax (2.0f, bar.getWidth() * std::abs (at - from)), bar.getHeight());
        };

        // Réglage symétrique autour de zéro (hauteur, pan, gains d'EQ...) : l'arc part du milieu.
        const auto isSigned = [&] (int k)
        {
            const auto id = session::pageParam (editor.shownPage(), k);

            if (! id)
                return false;

            const auto& info = model::paramInfo (*id);
            return info.minValue < 0.0f && info.maxValue > 0.0f && info.minValue == -info.maxValue;
        };

        for (int k = 0; k < kNumParams; ++k)
            if (info.active[(size_t) k])
                draw (hw::cell (k), juce::String::charToString ((juce::juce_wchar) ('A' + k)),
                      info.paramLongNames[(size_t) k].isNotEmpty() ? info.paramLongNames[(size_t) k] : info.paramNames[(size_t) k],
                      info.paramValues[(size_t) k], info.knobs[(size_t) k], info.locked[(size_t) k], isSigned (k));

        if (const auto extra = extraKnob())
        {
            const auto id = editor.knobParam (*extra);
            const float value = editor.paramValue (*id);
            draw (hw::cell (kNumParams), {}, *id == model::ParamId::FilterHighCut ? "HCUT" : "SEND",
                  juce::String (session::formatParam (*id, value)), session::paramToKnob (*id, value), editor.paramLocked (*id), false);
        }
    }

    // Bas de l'écran : le pas sélectionné, sinon le message (retour d'une action, invite, piste et pads) ;
    // dessous, l'aide sous la souris.
    void HardwareView::drawFooter (juce::Graphics& g) const
    {
        auto message = menu == Menu::TrigMode && menuHeld ? juce::String ("Shift held : Up / Down to choose a TRIG MODE")
                       : editor.message.isNotEmpty()      ? editor.message
                                                          : editor.midiPrompt();

        if (message.isEmpty())
            message = editor.noteRecordPrompt();

        if (message.isEmpty())
            message = editor.delayControl() ? editor.freezePrompt() : editor.modePrompt();

        const auto help = [&] (const juce::String& s)
        {
            text (g, s, hw::kHelpLine, mono (11.0f), colours::lcdInk.withAlpha (0.65f));
        };

        if (editor.lockStep >= 0)
        {
            // La ligne du pas est prise : le message passe à la place de l'aide.
            help (message.isNotEmpty() ? message : hint);
            const auto& step = editor.pattern().step (editor.selectedTrack, editor.lockStep);
            const auto button = [&] (Zone zone, const juce::String& label, bool on = false) { screenButton (g, zone, label, on); };

            text (g, "STEP " + juce::String (editor.lockStep + 1), hw::kFooter.withWidth (70.0f), mono (13.0f, true), colours::accent,
                  juce::Justification::centredLeft);
            button (Zone::CondPrev, "<");
            button (Zone::CondNext, ">");
            text (g, step.condition.isNone() ? juce::String ("ALWAYS")
                                             : juce::String (session::formatCondition (step.condition)).replace ("COND ", ""),
                  { boundsOf ({ Zone::CondPrev }).getRight(), hw::kFooter.getY(), 94.0f, hw::kFooter.getHeight() }, mono (11.0f, true),
                  colours::lcdInk);
            g.setColour (colours::accent.withAlpha (0.35f)); // cadre : la liste des conditions
            g.drawRoundedRectangle (boundsOf ({ Zone::CondList }), 3.0f, 1.0f);
            button (Zone::MicroEarly, "<");
            button (Zone::MicroLate, ">");
            text (g, juce::String (session::formatMicroTiming (step.microTiming)),
                  { boundsOf ({ Zone::MicroEarly }).getRight(), hw::kFooter.getY(), 86.0f, hw::kFooter.getHeight() }, mono (11.0f, true),
                  colours::lcdInk);
            button (Zone::Trigless, "TRIGLESS", step.trig == model::TrigType::Trigless);
            const bool record = step.record && (editor.stepMode == DecaTrackEditor::StepMode::Record || step.trig != model::TrigType::Sample);
            button (Zone::OneShot, "1SHOT", record ? step.isRecordOneShot() : step.isOneShot());
            button (Zone::Slide, "SLIDE", step.slide);
            button (Zone::Clear, "CLEAR");
            return;
        }

        help (hint);

        if (message.isEmpty()) // jamais vide : la piste et le rôle des pads
            message = statusInfo();

        auto line = hw::kFooter;

        if (editor.inSceneMode()) // DEL : les locks de la piste dans la scène (Suppr)
        {
            screenButton (g, Zone::SceneClear, "DEL LOCKS");
            line = line.withTrimmedLeft (190.0f).withTrimmedRight (190.0f);
        }

        g.setFont (mono (12.0f, true));
        g.setColour (colours::lcdInk);
        g.drawFittedText (message, line.toNearestInt(), juce::Justification::centred, 1, 0.7f);
    }
}
