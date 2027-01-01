#include "HardwareView.h"
#include "HardwareGeometry.h"
#include "OctaStyle.h"
#include "PluginEditor.h"
#include "PanelSkin.h"
#include "PluginProcessor.h"
#include "grid/GridStyle.h"

#include <decatrack/core/Version.h>
#include <decatrack/core/session/BankEditing.h>
#include <decatrack/core/session/ControlMapping.h>
#include <decatrack/core/session/FxMapping.h>
#include <decatrack/core/session/PatternEditing.h>
#include <decatrack/core/session/SceneEditing.h>
#include <decatrack/core/session/TrigEditing.h>

// Façade matérielle : dessin de la barre du haut, des pistes, des encodeurs, et du transport (pads : HardwarePads.cpp).
namespace decatrack::ui
{
    using grid::font;
    using grid::lcd;
    using grid::mono;
    using grid::text;

    void HardwareView::key (juce::Graphics& g, const Hit& hit, const juce::String& label, const KeyLook& look,
                            const juce::String& sub, Icon icon, bool teal) const
    {
        KeyLook shown = look;
        shown.pressed = shown.pressed || (pressed.zone == hit.zone && pressed.index == hit.index);
        fireLooks[{ static_cast<int> (hit.zone), hit.index }] = shown; // l'Akai Fire reprend ce qui est dessiné
        drawKey (g, { ControlKind::Key, boundsOf (hit), label, sub, -1, icon, teal }, shown);
    }

    void HardwareView::paint (juce::Graphics& g)
    {
        const ScopedHardwareSkin skin;
        g.addTransform (juce::AffineTransform::scale (scale()));
        drawBody (g, false); // sans les cadres de la grille
        g.addTransform (juce::AffineTransform::translation (kContentLeft, 0.0f));
        drawTop (g);

        if (deckOpen())
            drawDeck (g);
        else
        {
            if (editor.presets->open)
                drawPresets (g);
            else if (setExportShown())
                drawSetExport (g);
            else
                drawScreen (g);

            drawControls (g);
        }

        drawOctaFrame (g);
        drawCrossfader (g);
        drawSections (g);
        drawOctaBadge (g);
        drawPageKeys (g);
        drawTransport (g);
        drawPads (g);
        drawMenu (g);
    }

    void HardwareView::drawTop (juce::Graphics& g) const
    {
        text (g, juce::String (kNumTracks) + " TRACK PERFORMANCE SAMPLER", { hw::kLogoX + 3.0f, 63.0f, 186.0f, 14.0f }, font (9.5f, true), colours::metalSilk(),
              juce::Justification::centredLeft);
        text (g, "v" + juce::String (versionString().data()), { hw::kLogoX + 3.0f, 76.0f, 186.0f, 13.0f }, font (9.5f, true),
              colours::metalSilk(), juce::Justification::centredLeft);

        const auto patternBox = boundsOf ({ Zone::Pattern });
        lcd (g, patternBox);
        text (g, editor.project.selection.chain.empty() ? "PATTERN" : "CHAIN",
              patternBox.withHeight (18.0f).translated (0, 4), mono (10.0f), colours::lcdInk.withAlpha (0.65f));

        const auto nameArea = patternBox.withTrimmedTop (22.0f).withHeight (32.0f);

        if (editor.countInShown > 0)
            text (g, "-" + juce::String (editor.countInShown), nameArea, mono (34.0f, true), colours::accent);
        else
            text (g, session::patternName (editor.shownPattern), nameArea, mono (32.0f, true), colours::lcdInk);

        // Un autre pattern attend la fin de celui-ci : son nom clignote dessous.
        if (editor.changePending)
            text (g, "NEXT " + juce::String (session::patternName (editor.project.selection.pattern)),
                  patternBox.withTrimmedTop (56.0f).withHeight (18.0f), mono (15.0f, true),
                  colours::accent.withAlpha ((editor.blinkTicks / 8) % 2 == 0 ? 1.0f : 0.2f));

        const auto projectBox = boundsOf ({ Zone::Project }).getUnion (boundsOf ({ Zone::Tempo }));
        lcd (g, projectBox);
        juce::Path mark; // petit coin de couleur : menu au clic droit
        const auto corner = projectBox.reduced (4.0f).getTopRight();
        mark.addTriangle (corner.x - 7.0f, corner.y, corner.x, corner.y, corner.x, corner.y + 7.0f);
        g.setColour (colours::accent);
        g.fillPath (mark);
        text (g, "PROJECT", projectBox.withHeight (16.0f).translated (0, 4), mono (10.0f), colours::lcdInk.withAlpha (0.65f));
        g.setColour (colours::lcdInk);
        g.setFont (mono (15.0f, true));
        g.drawFittedText (editor.projectTitle, projectBox.withTrimmedTop (20.0f).withHeight (20.0f).reduced (6, 0).toNearestInt(),
                          juce::Justification::centred, 1, 0.6f);
        text (g, juce::String (editor.shownTempo(), 1) + "  " + (editor.playing ? ">" : "||") + "  " + (editor.hostTempo ? "HOST" : "INT"),
              projectBox.withTrimmedTop (42.0f).withHeight (16.0f), mono (11.0f), colours::lcdInk);

        key (g, { Zone::Undo }, "NO", {}, "Undo");
        key (g, { Zone::Redo }, "YES", {}, "Redo");
        key (g, { Zone::Skin }, "SKIN", {}, "Colour");
        // Au repos, la touche MIDI est dessinée ici ; son composant (MidiExportKey) la couvre.
        drawKey (g, { ControlKind::Key, midiKeyBounds(), "MIDI", "Export", -1, Icon::None, true }, {});
        KeyLook mixer;
        mixer.glow = deckOpen() && deck.mixerView() ? 1.0f : 0.0f;
        key (g, { Zone::Mix }, "MIX", mixer, "Mixer");

        key (g, { Zone::Save }, "SAVE", {}, "Part");
        key (g, { Zone::Reload }, "RELOAD", {}, "Part");

        const float level = editor.knobValue (kKnobLevel);
        drawKnobArc (g, hw::kLevel, level);
        drawKnobCap (g, hw::kLevel, level);
        text (g, "LEVEL", { hw::kLevel.getX() - 20.0f, hw::kLevel.getBottom() + 3.0f, hw::kLevel.getWidth() + 40.0f, 14.0f },
              font (10.0f, true), colours::metalSilk());

        drawKnob (g, { ControlKind::Knob, boundsOf ({ Zone::Master }), {}, {}, kKnobMaster }, session::levelDbToKnob (editor.project.masterLevelDb));
        text (g, "MASTER", { hw::kMaster.getX() - 20.0f, hw::kMaster.getBottom() + 3.0f, hw::kMaster.getWidth() + 40.0f, 14.0f }, font (11.0f, true), colours::metalInk());
        const int main = mix::MixerMeters::kMainMeter;
        drawMeter (g, hw::kMasterMeter, editor.meterLevels[(size_t) main], editor.clipHold[(size_t) main] > 0);
    }

    // Les pistes, dans l'écran : la choisie en négatif, celles qui sonnent en turquoise ; mute (rouge), solo
    // (couleur d'accent), cue et Freeze se lisent sur la case, le niveau dessous.
    void HardwareView::drawStrip (juce::Graphics& g) const
    {
        for (int t = 0; t < kNumTracks; ++t)
        {
            const auto cell = hw::stripCell (t);
            const auto& mix = editor.project.trackMix (t);
            const bool current = t == editor.selectedTrack;
            const bool sounding = editor.trackStates[(size_t) t] != TrackState::Stopped;
            const bool frozen = editor.delayControl() && (editor.freezeTracks >> t & 1u) != 0;
            // Mode Octatrack : pistes MIDI en bleu, T8 « MST », piste non conforme en rouge avec « ! ».
            const bool octa = editor.project.octatrack;
            const bool wrong = ! editor.project.allowsMachine (t, editor.sound (t).machine);
            const bool midiTrack = octa && model::isOctaMidiTrack (t);
            const auto colour = wrong ? octa::red : frozen ? colours::accent : midiTrack ? octa::blue
                                      : sounding ? colours::teal : colours::accent;
            const auto ink = wrong ? octa::red : mix.mute ? colours::red : mix.solo ? juce::Colours::white
                                   : mix.cue ? colours::teal : colour;

            if (current || frozen)
            {
                g.setColour (colour);
                g.fillRoundedRectangle (cell, 3.0f);
            }
            else
            {
                const bool bright = sounding || editor.dropTrack == t || wrong || (octa && editor.project.isMaster (t));
                g.setColour (mix.mute ? colours::red.withAlpha (0.7f) : colour.withAlpha (bright ? 0.9f : midiTrack ? 0.6f : 0.35f));
                g.drawRoundedRectangle (cell, 3.0f, editor.dropTrack == t ? 2.0f : 1.0f);
            }

            const auto mark = editor.project.isMaster (t) && ! octa ? " MST" : mix.mute ? " M" : mix.solo ? " S" : mix.cue ? " C" : "";
            const auto number = ! octa ? juce::String (t + 1)
                                : midiTrack ? "M" + juce::String (t - model::kOctaAudioTracks + 1)
                                : editor.project.isMaster (t) ? juce::String ("MST") : juce::String (t + 1);
            grid::text (g, number + (wrong ? " !" : mark), cell, grid::mono (12.0f, true), current || frozen ? grid::lcdBack : ink);

            const juce::Rectangle<float> meter (cell.getX() + 2.0f, cell.getBottom() + 2.0f, cell.getWidth() - 4.0f, 4.0f);
            g.setColour (colours::teal.withAlpha (0.15f));
            g.fillRect (meter);
            g.setColour (editor.clipHold[(size_t) t] > 0 ? colours::red : colours::teal);
            g.fillRect (meter.withWidth (meter.getWidth() * juce::jlimit (0.0f, 1.0f, editor.meterLevels[(size_t) t])));
        }
    }

    void HardwareView::drawControls (juce::Graphics& g) const
    {
        ScreenInfo info = editor.makeScreenInfo();

        for (int k = 0; k < kNumParams; ++k)
        {
            const auto bounds = hw::knob (k);
            const bool active = info.active[(size_t) k];
            drawKnobArc (g, bounds, active ? info.knobs[(size_t) k] : -1.0f);
            drawKnobCap (g, bounds, active ? info.knobs[(size_t) k] : 0.0f);
            const auto name = juce::String::charToString ((juce::juce_wchar) ('A' + k)) + "  "
                              + (active ? info.paramNames[(size_t) k] : juce::String ("-"));
            text (g, name, { bounds.getX() - 40.0f, bounds.getBottom() + 13.0f, bounds.getWidth() + 80.0f, 14.0f }, font (11.0f, true),
                  info.locked[(size_t) k] ? colours::onMetal (editor.inSceneMode() ? colours::accent : colours::teal) : colours::metalSilk());
        }
    }

    // Les deux scènes et le crossfader : toujours là, même sous le mixer ou le navigateur.
    void HardwareView::drawCrossfader (juce::Graphics& g) const
    {
        const auto ref = editor.editRef();

        for (int side = 0; side < 2; ++side)
        {
            KeyLook look;
            editor.sideKeyLook (side, look);
            const int scene = session::sideScene (editor.project, ref.bank, editor.pattern().partIndex, side);
            key (g, { side == 0 ? Zone::SceneA : Zone::SceneB }, juce::String (side == 0 ? "A " : "B ") + juce::String (scene + 1), look, "Scene");
        }

        drawFader (g, { ControlKind::Fader, hw::kFader, {}, {} }, editor.shownCrossfader);
    }

    // Les titres des groupes, soulignés d'un trait à crochets (sérigraphie de la façade).
    void HardwareView::drawSections (juce::Graphics& g) const
    {
        const auto section = [&] (float left, float right, float y, const char* title)
        {
            const auto face = font (9.5f, true);
            const float half = juce::GlyphArrangement::getStringWidth (face, title) / 2.0f + 6.0f;
            const float middle = (left + right) / 2.0f;
            g.setColour (colours::lightMetal ? colours::metalLine() : juce::Colour (0xff787b82));
            g.fillRect (left, y, juce::jmax (0.0f, middle - half - left), 1.0f);
            g.fillRect (middle + half, y, juce::jmax (0.0f, right - middle - half), 1.0f);
            g.fillRect (left, y, 1.0f, 5.0f);
            g.fillRect (right - 1.0f, y, 1.0f, 5.0f);
            text (g, title, { middle - half, y - 7.0f, half * 2.0f, 14.0f }, face,
                  colours::lightMetal ? colours::metalInk() : juce::Colour (0xffcdcdcd));
        };

        section (40.0f, 118.0f, 106.0f, "TRACK PAGES");
        section (40.0f, 126.0f, 476.0f, "TEMPO");
        section (40.0f, 312.0f, 608.0f, "TRANSPORT");
        section (40.0f, 312.0f, 712.0f, "PAD MODE");
        section (40.0f, 312.0f, 806.0f, "STEP PAGE");
        section (340.0f, 1268.0f, 514.0f, "CROSSFADER / PERFORM");

        if (! deckOpen()) // le grand écran couvre la colonne de droite
        {
            section (1118.0f, 1268.0f, 106.0f, "PATTERN");
            section (1118.0f, 1268.0f, 230.0f, "SOUND");
            section (1118.0f, 1268.0f, 326.0f, "RECORDERS");
        }
    }

    void HardwareView::drawPageKeys (juce::Graphics& g) const
    {
        // Les touches suivent l'ordre des pages ; le filtre et l'EQ allument FX1 (pageKey).
        const bool midi = model::isMidiMachine (editor.sound (editor.selectedTrack).machine); // machine MIDI : NOTE, ARP, CTRL1, CTRL2
        const char* const kPageKeys[] = { midi ? "NOTE" : "SRC", midi ? "ARP" : "AMP", "LFO", midi ? "CTRL1" : "FX1", midi ? "CTRL2" : "FX2" };

        for (int i = 0; i < session::kNumParamPages; ++i)
        {
            KeyLook look;
            look.glow = session::pageKey (editor.page) == i ? 1.0f : 0.0f;
            key (g, { Zone::Page, i }, kPageKeys[i], look);
            const auto r = boundsOf ({ Zone::Page, i });
            drawLed (g, { r.getX() - 8.0f, r.getCentreY() }, 3.0f, colours::accent, look.glow > 0.0f);
        }
    }

    void HardwareView::drawTransport (juce::Graphics& g) const
    {
        using Mode = DecaTrackEditor::StepMode;
        const auto mode = editor.stepMode;

        KeyLook record, play, click, fill, freeze;
        record.light = colours::red; // fixe : les pads sont des pas ; clignotant : enregistrement en jouant
        record.glow = editor.noteRecord ? ((editor.blinkTicks / 8) % 2 == 0 ? 1.0f : 0.25f) : (editor.gridRecord ? 1.0f : 0.0f);
        play.light = juce::Colour (0xff50eb82);
        play.glow = editor.playing ? 1.0f : 0.0f;
        click.light = colours::teal;
        click.glow = editor.processor.metronomeOn() ? 1.0f : 0.0f;
        fill.glow = editor.fillActive() ? 1.0f : 0.0f;
        freeze.glow = editor.freezeShown() ? 1.0f : 0.0f;
        const int countIn = editor.processor.countInLength();

        const auto shortcut = [&] (const Hit& hit, const char* letter, juce::Colour ink = colours::metalLetter())
        {
            text (g, letter, boundsOf (hit).reduced (6.0f, 4.0f), mono (10.0f, true), ink, juce::Justification::bottomRight);
        };

        key (g, { Zone::Copy }, {}, record, editor.noteRecord ? "Live rec" : editor.gridRecord ? "Grid rec" : "Rec / Copy", Icon::Record);
        shortcut ({ Zone::Copy }, "C", record.glow > 0.5f ? juce::Colours::white : colours::metalLetter());
        key (g, { Zone::Play }, {}, play, "Clear", Icon::Play);
        key (g, { Zone::Stop }, {}, {}, "Paste", Icon::Stop);
        key (g, { Zone::Tap }, "TAP", {}, "Tempo");
        key (g, { Zone::Click }, "CLICK", click, countIn == 0 ? juce::String ("No count") : "Count " + juce::String (countIn));
        key (g, { Zone::Fill }, "FILL", fill, "Key: W");
        key (g, { Zone::Freeze }, "FREEZE", freeze, "Key: M", Icon::None, true);
        // TRIG MODE : le mode des pads et son icône ; éteinte dans un autre mode (CHROM, REC TRIGS...).
        const int trig = editor.trigMode();
        KeyLook modeLook;
        modeLook.glow = trig >= 0 ? 1.0f : 0.0f;
        key (g, { Zone::KeyMode }, {}, modeLook, "Shift + Up / Down");
        const auto face = boundsOf ({ Zone::KeyMode });
        const auto name = trig >= 0 ? modeName (trig) : juce::String ("TRIG MODE");
        const auto nameFont = font (12.0f, true);
        const float nameWidth = juce::GlyphArrangement::getStringWidth (nameFont, name);
        const float iconWidth = trig >= 0 ? 24.0f : 0.0f;
        const float left = face.getCentreX() - (nameWidth + iconWidth) / 2.0f;
        const auto ink = trig >= 0 && ! colours::lightMetal ? colours::accent : colours::metalInk();

        if (trig >= 0)
        {
            g.setColour (ink);
            drawModeIcon (g, trig, left, face.getCentreY() - 5.6f, 1.6f);
        }

        text (g, name, { left + iconWidth - 4.0f, face.getY(), nameWidth + 8.0f, face.getHeight() }, nameFont, ink);

        KeyLook chromatic;
        chromatic.glow = mode == Mode::Chrom ? 1.0f : 0.0f;
        key (g, { Zone::KeyChrom }, {}, chromatic);
        g.setColour (mode == Mode::Chrom && ! colours::lightMetal ? colours::accent : colours::metalInk());
        drawPiano (g, boundsOf ({ Zone::KeyChrom }), 2.0f);

        if (! deckOpen())
        {
            KeyLook ptn, bank, chain, partLook, presetKey;
            ptn.glow = mode == Mode::PickPattern ? 1.0f : 0.0f;
            bank.glow = mode == Mode::PickBank ? 1.0f : 0.0f;
            chain.glow = editor.chaining() ? 1.0f : (editor.project.selection.chain.empty() ? 0.0f : 0.5f);
            partLook.glow = 1.0f;
            presetKey.glow = menu == Menu::PresetKit || editor.presets->open ? 1.0f : 0.0f;

            const auto ref = editor.editRef();
            const int part = editor.pattern().partIndex;
            key (g, { Zone::KeyBank }, "BANK", bank);
            key (g, { Zone::KeyPtn }, "PTN", ptn);
            key (g, { Zone::Part }, "PART " + juce::String (part + 1) + (session::partModified (editor.project, ref.bank, part) ? "*" : ""),
                 partLook);
            key (g, { Zone::Chain }, "CHAIN", chain);
            key (g, { Zone::PresetKit }, "PRESET / KIT", presetKey, "Key: L");
            key (g, { Zone::Donate }, {}, {}, "Donate", Icon::Heart);

            const bool looper = editor.sound (editor.selectedTrack).machine == model::MachineType::Pickup;

            for (int i = 0; i < 3; ++i)
            {
                constexpr int kKeys[] = { kKeyLoopRec, kKeyLoopStop, kKeyLoopClear };
                const juce::String shifted = i == 0 ? "Setup 1" : i == 1 ? "Setup 2" : looper ? "Double" : "";
                KeyLook look;
                editor.looperKeyLook (kKeys[i], look);
                key (g, { Zone::Rec, i }, "REC" + juce::String (i + 1), look, shifted);
                shortcut ({ Zone::Rec, i }, i == 0 ? "V" : i == 1 ? "B" : "N");
            }
        }

        const bool slots = mode == Mode::Slots || mode == Mode::SlotPads;
        key (g, { Zone::StepPage }, "PAGE", {}, editor.chaining() ? "Bank" : slots ? "Slots" : mode == Mode::Slice ? "Slices"
                 : pads() == Pads::Play && mode == Mode::Chrom ? "Octave" : "Length");
        const int pages = session::stepPageCount (editor.trackLength());

        for (int i = 0; i < session::kMaxStepPages; ++i)
        {
            const auto led = hw::stepPageLed (i);
            text (g, juce::String (i + 1), { led.x - 8.0f, led.y - 22.0f, 16.0f, 12.0f }, font (10.0f, true),
                  i < pages ? colours::metalInk() : colours::metalSilk().withAlpha (0.45f));
            drawLed (g, led, 4.0f, colours::accent, i == editor.stepPage);
        }
    }
}
