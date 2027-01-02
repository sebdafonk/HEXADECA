// Le Novation SL MkIII (version autonome). Les 16 pads sont ceux de la façade ; au-dessus, huit pistes (1 à 8 ou 9 à 16) ;
// sur les seize touches, les pages et les fonctions ; les potards sont A à F, LEVEL et MASTER ; les curseurs, les niveaux
// des huit pistes. Un appui vaut un clic sur la touche : mêmes modes, mêmes Maj.
#include "HardwareView.h"

#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <decatrack/core/session/ControlMapping.h>

namespace decatrack::ui
{
    namespace
    {
        constexpr int kSlButtons = 128, kSlPads = 256; // places dans fireHeld, après les notes du Fire
        constexpr juce::uint32 kIvory = 0xffe9e6de;

        fire::Rgb rgb (juce::Colour c, float level = 1.0f) { return fire::led (c.getARGB(), level); }
        fire::Rgb ivory (float level) { return fire::led (kIvory, level); }

        std::string ascii (const juce::String& s)
        {
            std::string out;

            for (auto p = s.getCharPointer(); ! p.isEmpty();)
            {
                const auto c = p.getAndAdvance();
                out += c < 127 ? static_cast<char> (c) : c == 0x2212 || c == 0x2014 ? '-' : c == 0xb7 || c == 0x2026 ? '.' : '?';
            }

            return out;
        }

        juce::String patternName (const session::PatternRef& ref)
        {
            return juce::String::charToString (static_cast<juce::juce_wchar> ('A' + ref.bank))
                   + juce::String (ref.pattern + 1).paddedLeft ('0', 2);
        }

        juce::Colour trackColour (const model::TrackMix& mix) { return mix.mute ? colours::red : mix.solo ? colours::teal : colours::accent; }
    }

    // ---- Les seize touches --------------------------------------------------------------------------

    HardwareView::Hit HardwareView::slSoftKey (int n)
    {
        static constexpr std::pair<Zone, int> keys[16] = {
            { Zone::Page, 0 }, { Zone::Page, 1 }, { Zone::Page, 2 }, { Zone::Page, 3 }, { Zone::Page, 4 }, { Zone::Mix, 0 }, { Zone::KeyMode, 0 }, { Zone::KeyChrom, 0 },
            { Zone::KeyPtn, 0 }, { Zone::KeyBank, 0 }, { Zone::Part, 0 }, { Zone::Chain, 0 }, { Zone::Rec, 0 }, { Zone::Rec, 1 }, { Zone::Rec, 2 }, { Zone::Freeze, 0 } };
        return { keys[n].first, keys[n].second };
    }

    juce::String HardwareView::slSoftLabel (int n)
    {
        static const char* const names[16] = { "SRC", "AMP", "LFO", "FX1", "FX2", "MIX", "MODE", "CHROM", "PTN", "BANK", "PART", "CHAIN", "REC1", "REC2", "REC3", "FREEZE" };
        return names[n];
    }

    juce::String HardwareView::slPadLabel (int pad) const { return fireLabel (2 * fire::kColumns + pad / 8 * fire::kColumns + pad % 8); }

    int HardwareView::slGroup() const { return editor.selectedTrack / 8 * 8; }

    // ---- Port ---------------------------------------------------------------------------------------

    void HardwareView::setSl (bool on, bool remember)
    {
        slOn = on;
        slState = SlDevice::State::closed;
        slTicks = 0;

        if (! on)
        {
            releaseSl();
            slDevice.close();
        }

        if (remember)
        {
            editor.processor.getSettings().setSlMk3 (on);
            editor.showMessage (on ? "SL MK3 ON" : "SL MK3 OFF");
        }
    }

    void HardwareView::releaseSl()
    {
        for (int i = kSlButtons; i < static_cast<int> (fireHeld.size()); ++i)
            fireUp (i);

        slShift = slAlt = slHeard = false;
        slFaderAt.fill (-1.0f);
        slCaught.fill (false);
    }

    void HardwareView::slTick()
    {
        if (slFaderTicks > 0)
            --slFaderTicks;

        if (! slOn)
            return;

        if (slTicks-- <= 0)
        {
            slTicks = 45; // toutes les 1,5 s
            const auto state = slDevice.poll (editor.processor.wrapperType == juce::AudioProcessor::wrapperType_Standalone);

            if (state != slState)
            {
                slState = state;

                if (state != SlDevice::State::connected)
                    releaseSl();

                editor.showMessage (state == SlDevice::State::connected ? "SL MK3: PRESS INCONTROL"
                                    : state == SlDevice::State::busy    ? "SL MK3 IS USED BY ANOTHER PROGRAM"
                                                                        : "SL MK3 NOT FOUND: PLUG IT IN");
            }
        }

        if (! slDevice.isOpen())
            return;

        if (++slResend >= 150) // diodes : renvoi complet toutes les 5 s
        {
            slResend = 0;
            slDevice.resend (false);
        }

        slDevice.show (slFrame());

        // Un nouveau message de l'application, sauf pendant qu'un curseur bouge : l'écran central le montre déjà.
        if (editor.messageTicks > 0 && (editor.messageTicks > slMessageTicks || editor.message != slNotified) && slFaderTicks == 0)
        {
            slNotified = editor.message;
            slDevice.notice (slNotified);
        }

        slMessageTicks = editor.messageTicks;

        if (slTicks % 3 == 0)
            slDevice.show (slScreens());
    }

    // ---- Commandes ----------------------------------------------------------------------------------

    void HardwareView::slFaderMoved (int fader, float value)
    {
        const auto i = static_cast<std::size_t> (fader);
        const int track = slGroup() + fader;
        const float now = session::levelDbToKnob (editor.project.trackMix (track).levelDb);
        const float last = std::exchange (slFaderAt[i], value);

        if (slFaderGroup != slGroup()) // les curseurs règlent d'autres pistes : à rejoindre de nouveau
        {
            slFaderGroup = slGroup();
            slCaught.fill (false);
        }

        if (slCaught[i] && std::abs (now - slFaderSet[i]) > 0.01f) // la valeur a changé ailleurs
            slCaught[i] = false;

        if (! slCaught[i])
            slCaught[i] = std::abs (value - now) <= 0.03f || (last >= 0.0f && (last - now) * (value - now) <= 0.0f);

        if (slFaderShown != track || slFaderTicks == 0) // nouveau geste : une étape d'annulation
            ++fireMerge;

        slFaderShown = track;
        slFaderTicks = 40;

        if (! slCaught[i])
            return;

        editor.setTrackLevel (track, value, fireMerge);
        slFaderSet[i] = session::levelDbToKnob (editor.project.trackMix (track).levelDb);
        editor.repaint();
    }

    void HardwareView::slMessage (const juce::MidiMessage& m)
    {
        if (! m.isController() && ! m.isNoteOnOrOff())
            return;

        if (! slHeard) // premier message : le mode InControl est actif
        {
            slHeard = true;
            slDevice.resend (true);
        }

        const int left = static_cast<int> (juce::ModifierKeys::leftButtonModifier);
        const int shift = slShift ? static_cast<int> (juce::ModifierKeys::shiftModifier) : 0;

        if (m.isNoteOnOrOff())
        {
            const int pad = sl::padOfNote (m.getNoteNumber());

            if (pad < 0)
                return;

            fireUp (kSlPads + pad);

            if (m.isNoteOn()) // ALT vaut le clic droit (choisir un pas)
            {
                const int flags = (slAlt ? static_cast<int> (juce::ModifierKeys::rightButtonModifier) : left) | shift;
                fireDown (kSlPads + pad, { Zone::Pad, pad }, flags, editor.presets->open ? false : pads() != Pads::Steps);
            }

            return;
        }

        const int cc = m.getControllerNumber(), v = m.getControllerValue();

        if (cc >= sl::knob1 && cc < sl::knob1 + 8) // encodeurs sans fin : 1..63 en avant, 127..65 en arrière
        {
            const int i = cc - sl::knob1, delta = v < 64 ? v : v - 128;

            if (delta == 0)
                return;

            if (slShift && i == 0)
                turnTempo (delta);
            else if (slShift && i == 6 && extraKnob())
                turnKnob (kKnobSend, delta, false);
            else if (slShift && i == 7) // le crossfader
            {
                editor.processor.beginCrossfaderGesture();
                editor.processor.moveCrossfader (juce::jlimit (0.0f, 1.0f, editor.processor.getCrossfader() + static_cast<float> (delta) / 127.0f));
                editor.processor.endCrossfaderGesture();
                editor.refreshCrossfader();
            }
            else
                turnKnob (i < 6 ? kKnobFirstParam + i : i == 6 ? kKnobLevel : kKnobMaster, delta, slShift);

            return;
        }

        if (cc >= sl::fader1 && cc < sl::fader1 + 8)
        {
            slFaderMoved (cc - sl::fader1, static_cast<float> (v) / 127.0f);
            return;
        }

        const bool down = v > 0;

        if (cc == sl::shiftKey || cc == sl::scene1)
        {
            (cc == sl::shiftKey ? slShift : slAlt) = down;
            return;
        }

        const int slot = kSlButtons + cc;

        if (! down)
        {
            fireUp (slot);
            return;
        }

        fireUp (slot);
        const auto click = [&] (Hit hit, int flags) { fireDown (slot, hit, flags, false); };
        const auto track = [&] (int t, int flags) { click ({ Zone::Strip, juce::jlimit (0, kNumTracks - 1, t) }, flags); };

        if (cc >= sl::select1 && cc < sl::select1 + 8) // Maj : mute, ALT : solo, comme Maj et Ctrl sur les cases
            track (slGroup() + cc - sl::select1, left | shift | (slAlt ? static_cast<int> (juce::ModifierKeys::ctrlModifier) : 0));
        else if (cc >= sl::soft1 && cc < sl::soft1 + 16)
        {
            const auto hit = slSoftKey (cc - sl::soft1);

            if (hit.zone == Zone::KeyMode) // TRACKS, TRIG, CHROM, SLICE, SLOT à la suite
            {
                editor.applyTrigMode ((juce::jmax (-1, editor.trigMode()) + 1) % DecaTrackEditor::kNumTrigModes);
                editor.repaint();
            }
            else
                fireDown (slot, hit, left | shift, hit.zone == Zone::Rec && hit.index == 0);
        }
        else
        {
            switch (cc)
            {
                case sl::grid:        click ({ Zone::PresetKit, 0 }, left); break;
                case sl::options:     click ({ slShift ? Zone::Reload : Zone::Save, 0 }, left); break;
                case sl::displayUp:   click ({ Zone::SceneA, 0 }, left | shift); break;
                case sl::displayDown: click ({ Zone::SceneB, 0 }, left | shift); break;
                case sl::scene2:      fireDown (slot, { Zone::Fill, 0 }, left | shift, true); break;
                case sl::padsUp:
                    editor.stepPage = juce::jmax (0, editor.stepPage - 1);
                    editor.repaint();
                    break;
                case sl::padsDown:    click ({ Zone::StepPage, 0 }, left); break;
                case sl::bankUp:      track (editor.selectedTrack % 8, left); break;
                case sl::bankDown:    track (editor.selectedTrack % 8 + 8, left); break;
                case sl::trackLeft:   track (editor.selectedTrack - (slShift ? 8 : 1), left); break;
                case sl::trackRight:  track (editor.selectedTrack + (slShift ? 8 : 1), left); break;
                case sl::duplicate:   click ({ slShift ? Zone::Stop : Zone::Copy, 0 }, left | static_cast<int> (juce::ModifierKeys::shiftModifier)); break;
                case sl::clearKey:    click ({ Zone::Play, 0 }, left | static_cast<int> (juce::ModifierKeys::shiftModifier)); break;
                case sl::record:      click ({ Zone::Copy, 0 }, left | shift | (slAlt ? static_cast<int> (juce::ModifierKeys::commandModifier) : 0)); break;
                case sl::play:        click ({ Zone::Play, 0 }, left | shift); break;
                case sl::stop:        click ({ Zone::Stop, 0 }, left | shift); break;
                case sl::loop:        click ({ slShift ? Zone::Tap : Zone::Click, 0 }, left); break;
                case sl::rewind:      click ({ Zone::Undo, 0 }, left); break;
                case sl::forward:     click ({ Zone::Redo, 0 }, left); break;
                default: break;
            }
        }
    }

    // ---- Diodes -------------------------------------------------------------------------------------

    sl::Frame HardwareView::slFrame() const
    {
        sl::Frame f;
        const auto led = [&f] (int n, fire::Rgb c) { f.rgb[static_cast<std::size_t> (n)] = c; };
        const auto palette = [&f] (int cc, int colour) { f.palette[static_cast<std::size_t> (cc)] = static_cast<std::uint8_t> (colour); };
        const auto drawn = [this] (Hit hit, float rest)
        {
            const auto look = fireLooks.find ({ static_cast<int> (hit.zone), hit.index });

            if (look != fireLooks.end() && (look->second.glow > 0.05f || look->second.pressed))
                return rgb (look->second.light, look->second.pressed ? 1.0f : juce::jmax (0.65f, look->second.glow));

            return rgb (colours::accent, rest);
        };

        // Les pads : ceux que montre l'Akai Fire, déjà calculés par la façade.
        const auto fireColours = fireFrame();

        for (int i = 0; i < sl::kPads; ++i)
            led (sl::ledPad1 + i, fireColours[static_cast<std::size_t> ((2 + i / 8) * fire::kColumns + i % 8)]);

        for (int i = 0; i < 16; ++i)
            led (sl::ledSoft1 + i, drawn (slSoftKey (i), 0.25f));

        for (int i = 0; i < 8; ++i)
        {
            const int t = slGroup() + i;
            const auto& mix = editor.project.trackMix (t);
            const bool sounding = editor.trackStates[static_cast<std::size_t> (t)] != TrackState::Stopped;
            palette (sl::select1 + i, sl::paletteFor (trackColour (mix).getARGB(), t != editor.selectedTrack && ! sounding));

            const float value = session::levelDbToKnob (mix.levelDb);
            const auto fader = static_cast<std::size_t> (i);
            const bool apart = slFaderAt[fader] >= 0.0f && (! slCaught[fader] || slFaderGroup != slGroup() || std::abs (value - slFaderSet[fader]) > 0.01f);
            led (sl::ledFader1 + i, apart ? ivory (0.35f) : rgb (trackColour (mix), 0.25f + 0.75f * value));
        }

        palette (sl::grid, editor.presets->open ? 3 : 1);
        palette (sl::options, 1);
        palette (sl::shiftKey, slShift ? 3 : 1);
        palette (sl::duplicate, 1);
        palette (sl::clearKey, 1);
        palette (sl::trackLeft, 1);
        palette (sl::trackRight, 1);
        palette (sl::play, editor.playing ? 21 : 27);
        palette (sl::loop, editor.processor.metronomeOn() ? 37 : 1);

        const bool recording = editor.noteRecord ? (editor.blinkTicks / 8) % 2 == 0 : editor.gridRecord;
        led (sl::ledRecord, rgb (colours::red, recording ? 1.0f : 0.25f));
        led (sl::ledStop, ivory (editor.playing ? 0.3f : 0.8f));
        led (sl::ledRewind, ivory (0.3f));
        led (sl::ledForward, ivory (0.3f));
        led (sl::ledScene1, rgb (colours::teal, slAlt ? 1.0f : 0.25f));
        led (sl::ledScene2, drawn ({ Zone::Fill, 0 }, 0.3f));
        led (sl::ledDisplayUp, drawn ({ Zone::SceneA, 0 }, 0.3f));
        led (sl::ledDisplayDown, drawn ({ Zone::SceneB, 0 }, 0.3f));
        led (sl::ledPadsUp, ivory (editor.stepPage > 0 ? 1.0f : 0.2f));
        led (sl::ledPadsDown, ivory (editor.stepPage > 0 ? 1.0f : 0.4f));
        led (sl::ledBankUp, ivory (slGroup() == 0 ? 1.0f : 0.2f));
        led (sl::ledBankDown, ivory (slGroup() == 8 ? 1.0f : 0.2f));
        return f;
    }

    // ---- Écrans -------------------------------------------------------------------------------------
    // Sous chaque potard : son nom et sa valeur ; en bas, la piste du bouton. Au centre : piste, pattern, page, état.

    sl::Screens HardwareView::slScreens() const
    {
        sl::Screens s;
        const auto info = editor.makeScreenInfo();
        const int selected = editor.selectedTrack;
        const auto set = [&s] (int column, const juce::String& name, const juce::String& value, float position, juce::Colour colour)
        {
            auto& c = s[static_cast<std::size_t> (column)];
            c.text[0] = ascii (name);
            c.text[1] = ascii (value);
            c.knob = juce::roundToInt (juce::jlimit (0.0f, 1.0f, position) * 127.0f);
            c.colour[0] = c.colour[1] = rgb (colour);
        };

        for (int k = 0; k < 6; ++k)
        {
            const auto i = static_cast<std::size_t> (k);

            if (i < info.paramNames.size() && info.active[i])
                set (k, info.paramNames[i], info.paramValues[i], info.knobs[i], info.locked[i] ? colours::lock : colours::accent);
        }

        const auto& mix = editor.project.trackMix (selected);
        set (6, "LEVEL", juce::String (session::formatLevelDb (mix.levelDb)), session::levelDbToKnob (mix.levelDb), colours::accent);
        set (7, "MASTER", juce::String (session::formatLevelDb (editor.project.masterLevelDb)), session::levelDbToKnob (editor.project.masterLevelDb), colours::accent);

        if (slShift)
        {
            set (0, "TEMPO", juce::String (editor.shownTempo(), 1), static_cast<float> ((editor.shownTempo() - 30.0) / 270.0), colours::teal);

            if (const auto extra = extraKnob())
            {
                const auto id = *editor.knobParam (*extra);
                set (6, id == model::ParamId::FilterHighCut ? "HCUT" : "SEND", juce::String (session::formatParam (id, editor.paramValue (id))),
                     session::paramToKnob (id, editor.paramValue (id)), colours::teal);
            }

            const float cross = editor.processor.getCrossfader();
            set (7, "XFADE", juce::String (juce::roundToInt (cross * 127.0f)), cross, colours::teal);
        }

        for (int i = 0; i < sl::kColumns; ++i)
        {
            const int t = slGroup() + i;
            auto& c = s[static_cast<std::size_t> (i)];
            c.text[3] = ascii ("T" + juce::String (t + 1));
            c.colour[2] = rgb (trackColour (editor.project.trackMix (t)));
            c.lit = t == selected;
        }

        static const char* const pageNames[] = { "SRC", "AMP", "LFO", "FX1", "FX2" };
        auto& centre = s[static_cast<std::size_t> (sl::kColumns)];
        centre.colour[0] = centre.colour[2] = rgb (trackColour (mix));
        centre.text[0] = ascii ("T" + juce::String (selected + 1) + " " + patternName (editor.editRef()));
        centre.text[1] = ascii (pageNames[juce::jlimit (0, 4, session::pageKey (editor.page))]);
        centre.text[2] = editor.gridRecord ? "GRID REC" : editor.noteRecord ? "LIVE REC" : editor.playing ? "PLAY" : "STOP";
        centre.text[3] = ascii (juce::String (editor.shownTempo(), 1) + " BPM");

        if (slFaderTicks > 0 && slFaderShown >= 0) // le curseur qui bouge
        {
            centre.text[2] = ascii ("T" + juce::String (slFaderShown + 1) + " LEVEL");
            centre.text[3] = ascii (juce::String (session::formatLevelDb (editor.project.trackMix (slFaderShown).levelDb)));
        }

        return s;
    }
}
