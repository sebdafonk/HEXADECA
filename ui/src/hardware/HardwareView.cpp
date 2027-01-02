#include "HardwareView.h"
#include "HardwareGeometry.h"
#include "PluginEditor.h"
#include "PlatformText.h"
#include "PluginProcessor.h"

#include <decatrack/core/session/ControlMapping.h>
#include <decatrack/core/session/FxMapping.h>

// Façade matérielle : zones, modes des pads, sous-pages de l'écran et aide.
namespace decatrack::ui
{
    namespace
    {
        constexpr std::uint64_t kMergeBase = 2'000'000; // gestes de la façade : une étape d'undo chacun
    }

    HardwareView::HardwareView (DecaTrackEditor& owner)
        : editor (owner), mergeId (kMergeBase),
          deck (owner, [this] (const juce::String& text) { hint = text; repaint(); })
    {
        addChildComponent (deck);
        setUpEntry();
        setUpTempoEntry();
        setUpPresetEntry();
        setOpaque (true);
        setMouseClickGrabsKeyboardFocus (false); // le clavier reste à l'éditeur
        fireDevice.onMessage = [this] (const juce::MidiMessage& m) { fireMessage (m); };
        slDevice.onMessage = [this] (const juce::MidiMessage& m) { slMessage (m); };

        if (editor.processor.wrapperType == juce::AudioProcessor::wrapperType_Standalone && editor.processor.getSettings().fire())
            setFire (true, false);

        if (editor.processor.wrapperType == juce::AudioProcessor::wrapperType_Standalone && editor.processor.getSettings().slMk3())
            setSl (true, false);
    }

    HardwareView::~HardwareView()
    {
        setFire (false, false);
        setSl (false, false);

        if (drag == Drag::Fader)
            editor.processor.endCrossfaderGesture(); // fenêtre fermée pendant un glisser
    }

    float HardwareView::scale() const noexcept { return (float) getWidth() / kBaseWidth; }
    juce::Point<float> HardwareView::toBase (juce::Point<float> p) const noexcept { return fromWindow (p, scale()); }

    juce::Rectangle<float> HardwareView::midiKeyBounds() noexcept { return hw::kMidiKey; }

    HardwareView::Pads HardwareView::pads() const
    {
        if (editor.picking())
            return editor.stepMode == DecaTrackEditor::StepMode::PickBank ? Pads::Banks : Pads::Patterns;

        if (editor.delayControl())
            return Pads::Freeze;

        if (editor.inSceneMode())
            return Pads::Scene;

        if (editor.chaining())
            return Pads::Chain;

        if (! editor.padsPlay())
            return Pads::Steps;

        return editor.inPlayMode() || editor.stepMode == DecaTrackEditor::StepMode::Slots ? Pads::Play : Pads::Tracks;
    }

    bool HardwareView::sampleButtons() const
    {
        const auto machine = editor.sound (editor.selectedTrack).machine;
        return session::pageKey (editor.page) == session::kSrcPage
               && (machine == model::MachineType::Flex || machine == model::MachineType::Static);
    }

    bool HardwareView::pickupButtons() const
    {
        return session::pageKey (editor.page) == session::kSrcPage && editor.sound (editor.selectedTrack).machine == model::MachineType::Pickup;
    }

    std::vector<HardwareView::SubPage> HardwareView::subPages() const
    {
        const int page = editor.page;

        if (page == session::kRecPage || page == session::kRec2Page)
            return { { "REC1", session::kRecPage }, { "REC2", session::kRec2Page } };

        if (model::isMidiMachine (editor.sound (editor.selectedTrack).machine))
        {
            switch (session::pageKey (page))
            {
                case session::kSrcPage: return { { "NOTE", session::kSrcPage }, { "SETUP", session::kSrcSetupPage } };
                case session::kAmpPage: return { { "ARP", session::kAmpPage }, { "SETUP", session::kTrigPage } };
                case session::kFx1Page: return { { "CTRL1", session::kFx1Page }, { "SETUP", session::kFx1TypePage } };
                case session::kLfoPage: break;
                default:                return { { "CTRL2", session::kFx1Page + 1 }, { "SETUP", session::kFx1TypePage + 1 } };
            }
        }

        switch (session::pageKey (page))
        {
            case session::kSrcPage:
                return { { "SRC", session::kSrcPage }, { "SETUP", session::kSrcSetupPage } };
            case session::kAmpPage:
                return { { "AMP", session::kAmpPage }, { "TRIG", session::kTrigPage } };
            case session::kLfoPage:
                return { { "LFO", session::kLfoPage }, { "LFO1", session::kLfo1Page }, { "LFO2", session::kLfo1Page + 1 },
                         { "LFO3", session::kLfo1Page + 2 }, { "DESIGN", session::kLfoDesignPage } };
            case session::kFx1Page:
                return { { "FX1", editor.fx1Page() } };
            default:
                return { { "FX2", session::kFx1Page + 1 } };
        }
    }

    std::optional<int> HardwareView::extraKnob() const
    {
        return editor.knobParam (kKnobSend) ? std::optional<int> (kKnobSend) : std::nullopt;
    }

    juce::Rectangle<float> HardwareView::boundsOf (const Hit& hit) const
    {
        using namespace hw;
        const int i = hit.index;

        switch (hit.zone)
        {
            case Zone::Pattern:  return kPattern;
            case Zone::Project:  return kProject;
            case Zone::Tempo:    return kTempo;
            case Zone::Undo:     return kUndo;
            case Zone::Redo:     return kRedo;
            case Zone::Skin:     return kSkin;
            case Zone::Donate:   return kDonate;
            case Zone::Chain:    return kChainKey;
            case Zone::Mix:      return kMix;
            case Zone::LevelKnob: return levelKnob (i);
            case Zone::MuteKey:   return muteKey (i);
            case Zone::SoloKey:   return soloKey (i);
            case Zone::ScreenMonitor:
                return { kGraph.getRight() - 54.0f, kGraph.getY() - 2.0f, 54.0f, 17.0f };
            case Zone::ScreenSlots:
            case Zone::ScreenLoad:
            case Zone::ScreenEdit:
            {
                const int from = hit.zone == Zone::ScreenSlots ? 2 : hit.zone == Zone::ScreenLoad ? 1 : 0;
                return { kGraph.getRight() - 54.0f - 60.0f * (float) from, kGraph.getY() - 2.0f, 54.0f, 17.0f };
            }
            case Zone::Save:     return kSave;
            case Zone::Reload:   return kReload;
            case Zone::Part:     return kPartKey;
            case Zone::Master:   return kMaster;
            case Zone::Level:    return kLevel;
            case Zone::KeyPtn:   return kPtnKey;
            case Zone::KeyBank:  return kBankKey;
            case Zone::Page:     return pageKeyRect (i);
            case Zone::Knob:     return knob (i);
            case Zone::SceneA:   return kSceneA;
            case Zone::SceneB:   return kSceneB;
            case Zone::Fader:    return kFader;
            case Zone::Copy:     return kRecord;
            case Zone::Play:     return kPlay;
            case Zone::Stop:     return kStop;
            case Zone::Tap:      return kTap;
            case Zone::Click:    return kClick;
            case Zone::Fill:     return kFill;
            case Zone::Freeze:   return kFreeze;
            case Zone::KeyMode:  return kModeKey;
            case Zone::KeyChrom: return kChromKey;
            case Zone::PresetKit: return kPresetKey;
            case Zone::Rec:      return recKey (i);
            case Zone::StepPage: return kStepPageKey;
            case Zone::Pad:      return pad (i);
            case Zone::Strip:    return stripCell (i);
            case Zone::SeqGroup: return seqGroup (i);
            case Zone::SeqRuler: return seqRuler (i);
            case Zone::SeqTrack: return seqTrack (i % kTracksPerGroup);
            case Zone::SeqName:  return seqName (i % kTracksPerGroup);
            case Zone::SeqMute:  return seqMute (i % kTracksPerGroup);
            case Zone::SeqSolo:  return seqSolo (i % kTracksPerGroup);
            case Zone::SeqLevel: return seqLevel (i % kTracksPerGroup);
            case Zone::SeqStep:  return seqCell ((i / kNumSteps) % kTracksPerGroup, i % kNumSteps);
            case Zone::Cell:     return cell (i);
            case Zone::Graph:    return kGraph;

            case Zone::SubPage: // centrés dans l'en-tête de l'écran
            {
                const float width = 52.0f, total = width * (float) subPages().size();
                return { kHeader.getCentreX() - total / 2.0f + width * (float) i, kHeader.getY(), width - 4.0f, kHeader.getHeight() };
            }

            case Zone::CondPrev:   return { kFooter.getX() + 72.0f, kFooter.getY(), 22.0f, kFooter.getHeight() };
            case Zone::CondNext:   return { kFooter.getX() + 188.0f, kFooter.getY(), 22.0f, kFooter.getHeight() };
            case Zone::MicroEarly: return { kFooter.getX() + 220.0f, kFooter.getY(), 22.0f, kFooter.getHeight() };
            case Zone::MicroLate:  return { kFooter.getX() + 328.0f, kFooter.getY(), 22.0f, kFooter.getHeight() };
            case Zone::CondList:   return { kFooter.getX() + 96.0f, kFooter.getY(), 90.0f, kFooter.getHeight() };
            case Zone::SceneClear: return { kFooter.getX() + 96.0f, kFooter.getY(), 80.0f, kFooter.getHeight() };
            case Zone::Trigless:   return { kFooter.getX() + 358.0f, kFooter.getY(), 74.0f, kFooter.getHeight() };
            case Zone::OneShot:    return { kFooter.getX() + 436.0f, kFooter.getY(), 64.0f, kFooter.getHeight() };
            case Zone::Slide:      return { kFooter.getX() + 504.0f, kFooter.getY(), 66.0f, kFooter.getHeight() };
            case Zone::Clear:      return { kFooter.getX() + 574.0f, kFooter.getY(), 86.0f, kFooter.getHeight() };
            case Zone::OctaBadge:
            case Zone::OctaRow:
            case Zone::OctaGoTo:
            case Zone::OctaDone:
            case Zone::MachineBox: return octaBounds (hit);
            case Zone::None:       break;
            default:               break; // navigateur de presets : positions dans HardwarePresetGeometry.h
        }

        return {};
    }

    HardwareView::Hit HardwareView::hitAt (juce::Point<float> p) const
    {
        const auto in = [&] (Zone zone, int count) -> std::optional<Hit>
        {
            for (int i = 0; i < count; ++i)
                if (boundsOf ({ zone, i }).contains (p))
                    return Hit { zone, i };

            return std::nullopt;
        };

        if (const auto hit = setExportHit (p)) // le rapport de l'export couvre l'écran (HardwareExport.cpp)
            return *hit;

        if (const auto hit = octaHit (p)) // voyant, liste et choix de la machine (HardwareOcta.cpp)
            return *hit;

        // Le grand écran cache les pistes, l'écran et les encodeurs : seuls ses niveaux restent à la façade.
        if (deckOpen() && hw::kDeck.contains (p))
        {
            if (deck.mixerView())
                for (const auto zone : { Zone::LevelKnob, Zone::MuteKey, Zone::SoloKey }) // les 8 pistes du lot montré
                    for (int t = editor.firstShownTrack(); t < juce::jmin (kNumTracks, editor.firstShownTrack() + kTracksPerGroup); ++t)
                        if (boundsOf ({ zone, t }).contains (p))
                            return { zone, t };

            return {};
        }

        for (const auto zone : { Zone::Project, Zone::Tempo, Zone::Pattern, Zone::Undo, Zone::Redo, Zone::Skin, Zone::Chain,
                                 Zone::Mix, Zone::Save, Zone::Reload, Zone::Master, Zone::SceneA, Zone::SceneB, Zone::Fader,
                                 Zone::Copy, Zone::Play, Zone::Stop, Zone::Tap, Zone::Click, Zone::Fill, Zone::Freeze,
                                 Zone::KeyMode, Zone::KeyChrom, Zone::StepPage, Zone::KeyPtn, Zone::KeyBank, Zone::Part,
                                 Zone::Level, Zone::PresetKit, Zone::Donate })
            if (const auto hit = in (zone, 1))
                return *hit;

        // Le navigateur de presets couvre l'écran ; les encodeurs, le transport et les pads restent.
        if (editor.presets->open && hw::kScreen.contains (p))
            return presetHit (p);

        for (const auto& [zone, count] : { std::pair { Zone::Page, session::kNumParamPages }, std::pair { Zone::Knob, kNumParams },
                                           std::pair { Zone::Rec, 3 }, std::pair { Zone::Strip, kNumTracks } })
            if (const auto hit = in (zone, count))
                return *hit;

        if (const auto hit = in (Zone::SubPage, (int) subPages().size()))
            return *hit;

        if (sampleButtons())
            for (const auto zone : { Zone::ScreenSlots, Zone::ScreenLoad, Zone::ScreenEdit })
                if (const auto hit = in (zone, 1))
                    return *hit;

        if (pickupButtons())
            if (const auto hit = in (Zone::ScreenMonitor, 1))
                return *hit;

        if (editor.lockStep < 0 && editor.inSceneMode())
            if (const auto hit = in (Zone::SceneClear, 1))
                return *hit;

        if (editor.lockStep >= 0) // la ligne du pas sélectionné
            for (const auto zone : { Zone::CondList, Zone::CondPrev, Zone::CondNext, Zone::MicroEarly, Zone::MicroLate, Zone::Slide, Zone::Clear,
                                     Zone::Trigless, Zone::OneShot })
                if (const auto hit = in (zone, 1))
                    return *hit;

        if (const auto hit = in (Zone::Cell, kNumParams + (extraKnob() ? 1 : 0)))
            return *hit;

        if (const auto hit = in (Zone::Graph, 1))
            return *hit;

        if (sequencer())
            return sequencerHit (p).value_or (Hit {});

        if (const auto hit = in (Zone::Pad, kNumSteps))
            return *hit;

        return {};
    }

    int HardwareView::trackAt (juce::Point<float> p) const
    {
        if (deckOpen() && hw::kDeck.contains (p))
            return -1;

        for (int t = 0; t < kNumTracks; ++t)
            if (hw::stripCell (t).expanded (1.0f, 6.0f).contains (p))
                return t;

        if (sequencer()) // chaque ligne est la cible de sa piste
        {
            for (int t = editor.firstShownTrack(); t < juce::jmin (kNumTracks, editor.firstShownTrack() + kTracksPerGroup); ++t)
                if (hw::seqRow (t % kTracksPerGroup).contains (p))
                    return t;

            return -1;
        }

        if (pads() == Pads::Tracks) // les pads d'une piste en sont aussi la cible
            for (int t = 0; t < kNumTracks; ++t)
                if (hw::pad (t).contains (p))
                    return t;

        return -1;
    }

    juce::String HardwareView::hintFor (const Hit& hit) const
    {
        switch (hit.zone)
        {
            case Zone::Donate:    return "DONATE: support HEXADECA on ko-fi.com/dafonk (opens your web browser)";
            case Zone::PresetKit: return "PRESET / KIT: load, save and manage sounds and kits  -  L";
            case Zone::Project: return "Click: project menu  -  right-click: interface (Shift+X), tempo, metronome  -  Shift+click: save";
            case Zone::Tempo:   return "Drag: tempo  -  Shift: 0.1 BPM";
            case Zone::Pattern: return "Click: choose a bank and a pattern";
            case Zone::Strip:   return "Click: select  -  Shift: mute  -  " DECATRACK_COMMAND_KEY ": solo  -  right-click: cue";
            case Zone::SeqStep:
                if (pads() == Pads::Play)
                    return hit.index / kNumSteps == editor.selectedTrack
                               ? "Pads of the selected track: play while held  -  F1-F12: other track"
                               : "Click: select this track, its row becomes the pads";

                return editor.recOn() ? "Trigs: click or drag  -  right-click: p-locks  -  Shift+letter held + knob: p-lock"
                                      : "REC off: round key (Shift+R) to enter trigs  -  right-click: select  -  Shift+click: end";
            case Zone::SeqRuler: return "Shift+click: pattern ends here";
            case Zone::SeqTrack: return "Click or F1-F12: select track  -  Shift: mute";
            case Zone::SeqName:  return "Click: select track  -  double-click: load a sample  -  drop a file";
            case Zone::SeqMute:  return "Mute";
            case Zone::SeqSolo:  return "Solo";
            case Zone::SeqLevel: return "Drag: level  -  Shift: fine  -  double-click: 0 dB  -  right-click: MIDI learn";
            case Zone::SeqGroup: return editor.project.octatrack ? "Show the audio tracks (T1-T8) or the MIDI tracks (T9-T16)"
                                                                 : "Show tracks T1-T8 or T9-T16";
            case Zone::OctaBadge: return "OCTATRACK MODE: T1-T8 audio, T9-T16 MIDI, T8 master  -  click: tracks to fix  -  off: project menu";
            case Zone::OctaRow:   return "Click: select  -  double-click: go to the track  -  Up / Down, Return";
            case Zone::MachineBox: return "Click: choose the machine  -  Esc: close";
            case Zone::Freeze:  return "FREEZE: the pads retrigger the delay only  -  M: hold";
            case Zone::KeyMode: return "TRIG MODE: what the pads play  -  Shift+Up / Down, or click";
            case Zone::KeyChrom: return "Chromatic pads  -  right-click: scale of the track";
            case Zone::Level:   return "Level of the selected track  -  drag, Shift: fine, double-click: 0 dB  -  right-click: MIDI learn";
            case Zone::Knob:    return "Drag: set  -  Shift: fine  -  double-click: default or unlock  -  right-click: MIDI learn";
            case Zone::Cell:    return "Drag: set  -  Shift: fine  -  double-click: type a value  -  right-click: MIDI learn";
            case Zone::Page:
                return hit.index < 3    ? "Parameter page  -  click again for its next sub-page"
                       : hit.index == 3 ? "Effect 1  -  click again: list of effects, filter and EQ"
                                        : "Effect 2  -  click again: list of effects";
            case Zone::Mix:     return "Mixer: levels, balance, routing, MIDI, length, swing  -  again: close";
            case Zone::LevelKnob:  return "Track level  -  drag, double-click: 0 dB  -  right-click: MIDI learn";
            case Zone::MuteKey:    return "Mute the track";
            case Zone::SoloKey:    return "Solo the track";
            case Zone::ScreenSlots: return "Sample slots of the project  -  with a step selected: sample lock";
            case Zone::ScreenLoad: return "Load a sample";
            case Zone::ScreenMonitor: return "Hear the input while recording (Pickup): on / off";
            case Zone::ScreenEdit: return "Sample editor: trim, slices, edit, attributes, file";
            case Zone::CondList:   return "Choose a condition in the list";
            case Zone::Graph:   return "Double-click: sample editor (empty: load a sample)";
            case Zone::Pad:
                if (pads() == Pads::Steps)
                    return "Trigs: click or drag  -  right-click: p-locks  -  Shift+letter held + knob: p-lock  -  Shift+click: end";

                return pads() != Pads::Tracks ? "" : "Play the track while held  -  REC (round key): enter steps";
            case Zone::Fader:    return "Crossfader between scene A and scene B  -  right-click: MIDI learn";
            case Zone::SceneA:
            case Zone::SceneB:   return "Edit the scenes of this side  -  Shift+click: mute the side";
            case Zone::Part:     return "Part of this pattern  -  click or P + 1..4  -  right-click: save, reload, copy";
            case Zone::KeyPtn:   return "Pads 1 - 16 choose the next pattern  -  Esc: leave";
            case Zone::KeyBank:  return "Pads A - P choose the bank, then PTN and a pad for its pattern";
            case Zone::Copy:     return "REC (C): pads enter steps  -  " DECATRACK_COMMAND_KEY "+click or Shift+R: live recording  -  Shift+click: copy";
            case Zone::Rec:      return hit.index == 0   ? "REC1 (V): record  -  Shift: recording setup 1"
                                        : hit.index == 1 ? "REC2 (B): stop  -  Shift: recording setup 2"
                                                         : "REC3 (N): clear  -  Shift on a looper: double the loop";
            case Zone::Play:     return "Play (Space)  -  Shift+click: clear the pattern";
            case Zone::Stop:     return "Stop (stopped: arm one-shots)  -  Shift+click: paste the pattern  -  right-click: one-shots";
            case Zone::Trigless: return "Trigless trig: no sample, LFOs and filter envelope restart";
            case Zone::OneShot:  return "One-shot: plays once, until re-armed";
            case Zone::StepPage: return "Next 16 steps  -  Shift+click: longer pattern";
            default:             return "";
        }
    }
}
