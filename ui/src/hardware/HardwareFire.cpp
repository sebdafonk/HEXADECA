// L'Akai Fire (version autonome). À gauche, les 16 pistes sur deux rangées puis les 16 pads de la façade ; à
// droite, les touches de la façade. Un appui sur le Fire vaut un clic sur la touche : mêmes modes, mêmes Maj.
#include "HardwareView.h"

#include "../grid/GridStyle.h"
#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <decatrack/core/session/ControlMapping.h>

namespace decatrack::ui
{
    namespace
    {
        constexpr float kRest = 0.4f; // touche au repos : repérable, sans concurrencer les actives

        fire::Rgb led (juce::Colour c, float level) { return fire::led (c.getARGB(), level); }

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
    }

    // ---- Port ---------------------------------------------------------------------------------------

    void HardwareView::setFire (bool on, bool remember)
    {
        fireOn = on;
        fireState = FireDevice::State::closed;
        fireTicks = 0;

        if (! on)
        {
            releaseFire();
            fireDevice.close();
        }

        if (remember)
        {
            editor.processor.getSettings().setFire (on);
            editor.showMessage (on ? "AKAI FIRE ON" : "AKAI FIRE OFF");
        }
    }

    // Touches encore tenues : le Fire ne les relâchera plus.
    void HardwareView::releaseFire()
    {
        for (int note = 0; note < 128; ++note)
            fireUp (note);

        fireShift = fireAlt = false;
    }

    void HardwareView::fireTick()
    {
        if (fireKnobTicks > 0 && --fireKnobTicks == 0)
            fireKnob = -1;

        if (! fireOn)
            return;

        if (fireTicks-- <= 0)
        {
            fireTicks = 45; // toutes les 1,5 s
            const auto state = fireDevice.poll (editor.processor.wrapperType == juce::AudioProcessor::wrapperType_Standalone);

            if (state != fireState)
            {
                fireState = state;

                if (state != FireDevice::State::connected)
                    releaseFire();

                editor.showMessage (state == FireDevice::State::connected ? "AKAI FIRE CONNECTED"
                                    : state == FireDevice::State::busy    ? "AKAI FIRE IS USED BY ANOTHER PROGRAM"
                                                                          : "AKAI FIRE NOT FOUND: PLUG IT IN");
            }
        }

        if (! fireDevice.isOpen())
            return;

        fireDevice.show (fireFrame());
        fireDevice.lights (fireLamps());

        if (fireTicks % 3 == 0)
            fireDevice.show (fireScreen());
    }

    fire::Lamps HardwareView::fireLamps() const
    {
        // REC : allumé en grid rec, clignotant pendant l'enregistrement en jouant, comme la touche à l'écran.
        fire::Lamps lamps { editor.playing, editor.noteRecord ? (editor.blinkTicks / 8) % 2 == 0 : editor.gridRecord, editor.processor.metronomeOn(), fireShift, {} };
        const int first = (editor.selectedTrack / 4 * 4) ^ (fireAlt ? 4 : 0);

        for (int i = 0; i < 4; ++i)
        {
            const auto& mix = editor.project.trackMix (first + i);
            lamps.tracks[static_cast<std::size_t> (i)] = mix.solo ? 3 : mix.mute ? 2 : 1;
        }

        return lamps;
    }

    // ---- Disposition --------------------------------------------------------------------------------

    std::optional<HardwareView::Hit> HardwareView::fireKey (int n) const
    {
        constexpr Zone none = Zone::None;
        static constexpr std::pair<Zone, int> keys[32] = {
            { Zone::Undo, 0 }, { Zone::Redo, 0 }, { none, 0 }, { Zone::Mix, 0 }, { Zone::Skin, 0 }, { Zone::Save, 0 }, { Zone::Reload, 0 }, { Zone::PresetKit, 0 },
            { Zone::Page, 0 }, { Zone::Page, 1 }, { Zone::Page, 2 }, { Zone::Page, 3 }, { Zone::Page, 4 }, { none, 0 }, { Zone::Tap, 0 }, { Zone::Click, 0 },
            { Zone::KeyBank, 0 }, { Zone::KeyPtn, 0 }, { Zone::Part, 0 }, { Zone::Chain, 0 }, { none, 0 }, { Zone::Rec, 0 }, { Zone::Rec, 1 }, { Zone::Rec, 2 },
            { Zone::SceneA, 0 }, { Zone::SceneB, 0 }, { Zone::Freeze, 0 }, { Zone::Fill, 0 }, { none, 0 }, { Zone::KeyMode, 0 }, { Zone::KeyChrom, 0 }, { Zone::StepPage, 0 } };

        if (n < 0 || n >= 32 || keys[n].first == none)
            return std::nullopt;

        return Hit { keys[n].first, keys[n].second };
    }

    juce::String HardwareView::fireLabel (int pad) const
    {
        const int row = pad / fire::kColumns, column = pad % fire::kColumns;

        if (column < 8)
            return row < 2 ? "T" + juce::String (row * 8 + column + 1) : juce::String ((row - 2) * 8 + column + 1);

        static const char* const names[32] = { "NO", "YES", "", "MIX", "SKIN", "SAVE", "RELOAD", "PRESET", "SRC", "AMP", "LFO", "FX1", "FX2", "", "TAP", "CLICK",
                                               "BANK", "PTN", "PART", "CHAIN", "", "REC1", "REC2", "REC3", "A", "B", "FREEZE", "FILL", "", "MODE", "CHROM", "PAGE" };
        return names[row * 8 + column - 8];
    }

    // ---- Couleurs -----------------------------------------------------------------------------------

    fire::Frame HardwareView::fireFrame() const
    {
        fire::Frame frame {};
        const auto at = [&] (int row, int column) -> fire::Rgb& { return frame[static_cast<std::size_t> (row * fire::kColumns + column)]; };
        const auto& pattern = editor.pattern();
        const int track = editor.selectedTrack;
        const int played = editor.playing ? session::playingStep (pattern, track, editor.trackTicks[static_cast<std::size_t> (track)]) : -1;

        // Les 16 pistes : choisie, muette, en solo, qui sonne.
        for (int t = 0; t < kNumTracks; ++t)
        {
            const auto& mix = editor.project.trackMix (t);
            const bool sounding = editor.trackStates[static_cast<std::size_t> (t)] != TrackState::Stopped;
            const auto colour = mix.mute ? colours::red : mix.solo ? colours::teal : colours::accent;
            at (t / 8, t % 8) = led (colour, t == track ? 1.0f : sounding ? 0.75f : mix.mute || mix.solo ? 0.5f : 0.3f);
        }

        // Les 16 pads de la façade.
        const auto kind = pads();

        for (int i = 0; i < kNumSteps; ++i)
        {
            auto& cell = at (2 + i / 8, i % 8);

            if (kind == Pads::Steps)
            {
                const int index = editor.stepPage * kNumSteps + i;

                if (index >= pattern.trackLength (track))
                    continue;

                const auto& step = pattern.step (track, index);

                if (step.hasTrig())
                    cell = led (grid::trigColour (step), step.isOneShot() && (editor.spentOneShots >> track & 1u) != 0 ? 0.35f : 1.0f);
                else if (step.record)
                    cell = led (colours::red, 0.6f);
                else if (! step.locks.empty())
                    cell = led (colours::teal, 0.3f);

                if (index == played || (index < 64 && (editor.selectedSteps() >> index & 1u) != 0))
                    cell = fire::kWhite;

                continue;
            }

            if (kind == Pads::Tracks)
            {
                KeyLook look;
                editor.trigPadLook (i, look);
                const bool sounding = editor.trackStates[static_cast<std::size_t> (i)] != TrackState::Stopped;
                const float glow = look.pressed ? 1.0f : sounding && ! look.dim ? 0.8f : i == track ? 0.4f : 0.0f;
                cell = led (colours::accent, glow);
            }
            else
            {
                KeyLook look;
                juce::String label = juce::String (i + 1);

                if (kind == Pads::Freeze)
                    editor.freezeKeyLook (i, look, label);
                else if (kind == Pads::Scene)
                    editor.sceneStepLook (i, look);
                else if (kind == Pads::Chain)
                    editor.chainKeyLook (i, look);
                else if (kind == Pads::Patterns || kind == Pads::Banks)
                    editor.pickKeyLook (i, look, label);
                else
                    editor.playKeyLook (i, look, label);

                // Éteinte à l'écran mais avec son nom : un peu de lumière, pour la trouver sur le Fire.
                if (label.isNotEmpty() && ! look.dim)
                    cell = led (look.light, look.pressed || look.selected ? 1.0f : juce::jmax (0.28f, look.glow));
            }

            if (played >= 0 && session::pageOfStep (played) == editor.stepPage && played % kNumSteps == i)
                cell = fire::kWhite;
        }

        // Les touches : l'aspect dessiné à l'écran.
        for (int n = 0; n < 32; ++n)
        {
            const auto hit = fireKey (n);

            if (! hit)
                continue;

            auto& cell = at (n / 8, 8 + n % 8);
            const auto drawn = fireLooks.find ({ static_cast<int> (hit->zone), hit->index });

            if (drawn != fireLooks.end() && (drawn->second.glow > 0.05f || drawn->second.pressed))
                cell = led (drawn->second.light, drawn->second.pressed ? 1.0f : juce::jmax (0.65f, drawn->second.glow));
            else
                cell = led (colours::accent, kRest);
        }

        return frame;
    }

    // ---- Écran --------------------------------------------------------------------------------------
    // Piste et pattern ; page et tempo ; les six encodeurs A à F (ou le message) ; les 16 pas montrés.

    fire::Screen HardwareView::fireScreen() const
    {
        fire::Screen screen;
        const auto line = [&] (const juce::String& text, int y, int x = 0, int size = 1) { screen.text (ascii (text), x, y, size); };
        const auto right = [&] (const juce::String& text, int y, int size = 1)
        {
            const auto a = ascii (text);
            screen.text (a, 128 - 6 * size * static_cast<int> (a.size()) + size, y, size);
        };

        const auto& pattern = editor.pattern();
        const int track = editor.selectedTrack;
        const int played = editor.playing ? session::playingStep (pattern, track, editor.trackTicks[static_cast<std::size_t> (track)]) : -1;

        line ("T" + juce::String (track + 1), 0, 0, 2);
        right (patternName (editor.editRef()), 0, 2);

        static const char* const pages[] = { "SRC", "AMP", "LFO", "FX1", "FX2" };
        juce::String where = pages[juce::jlimit (0, 4, session::pageKey (editor.page))];
        where << (editor.gridRecord ? " GRID REC" : editor.noteRecord ? " LIVE REC" : editor.playing ? " PLAY" : "");
        line (where, 17);
        right (juce::String (editor.shownTempo(), 1), 17);

        // Les 16 pas de la page montrée : trigs, tête de lecture, pas choisi.
        for (int i = 0; i < kNumSteps; ++i)
        {
            const int index = editor.stepPage * kNumSteps + i;

            if (index >= pattern.trackLength (track))
                continue;

            screen.fill (i * 8, 63, 6, 1);

            if (pattern.step (track, index).hasTrig())
                screen.fill (i * 8, 59, 6, 3);

            if (index == played)
                screen.fill (i * 8, 57, 6, 7);
            else if (index < 64 && (editor.selectedSteps() >> index & 1u) != 0)
                screen.fill (i * 8, 56, 6, 2);
        }

        if (fireKnobTicks > 0 && (fireKnob == kKnobLevel || fireKnob == kKnobMaster))
        {
            const float value = editor.knobValue (fireKnob);
            line (fireKnob == kKnobLevel ? "TRACK LEVEL" : "MASTER LEVEL", 28);
            screen.fill (0, 46, 128, 1);
            screen.fill (0, 40, juce::roundToInt (value * 128.0f), 5);
            return screen;
        }

        if (fireKnobTicks == 0 && editor.messageTicks > 0 && editor.message.isNotEmpty()) // un potard tourné passe devant
        {
            const auto words = juce::StringArray::fromTokens (editor.message, " ", "");
            juce::StringArray rows;
            juce::String row;

            for (const auto& word : words)
            {
                if (row.isNotEmpty() && (row + " " + word).length() > 21)
                {
                    rows.add (row);
                    row = {};
                }

                row << (row.isEmpty() ? "" : " ") << word;
            }

            rows.add (row);

            for (int i = 0; i < juce::jmin (3, rows.size()); ++i)
                line (rows[i], 27 + 9 * i);

            return screen;
        }

        // A B C à gauche, D E F à droite : le nom puis la valeur ; « > » sur celui qu'on tourne.
        const auto info = editor.makeScreenInfo();

        for (int knob = 0; knob < 6; ++knob)
        {
            const auto i = static_cast<std::size_t> (knob);

            if (i >= info.paramNames.size() || ! info.active[i])
                continue;

            const bool turning = fireKnobTicks > 0 && fireKnob == kKnobFirstParam + knob;
            const auto name = turning ? ">" + info.paramNames[i].substring (0, 3) : info.paramNames[i].substring (0, 4);
            const int x = knob < 3 ? 0 : 66, y = 27 + 9 * (knob % 3);
            line (name, y, x);
            line (info.paramValues[i].substring (0, 5), y, x + 30);
        }

        return screen;
    }

    // ---- Ce que le Fire envoie ----------------------------------------------------------------------

    void HardwareView::fireDown (int note, const Hit& hit, int modifiers, bool momentary)
    {
        const auto now = juce::Time::getCurrentTime();
        const auto centre = juce::Point<float>();
        const juce::MouseEvent event { juce::Desktop::getInstance().getMainMouseSource(), centre, juce::ModifierKeys (modifiers),
                                       0.5f, 0.0f, 0.0f, 0.0f, 0.0f, this, this, now, centre, now, 1, false };

        if (menu != Menu::None) // un menu ouvert attend la souris
            closeMenu (false);

        pressed = hit;

        if (hit.zone == Zone::Pad && editor.presets->open)
            editor.pressPresetPad (hit.index, event.mods.isShiftDown());
        else if (hit.zone == Zone::Pad)
            pressPad (hit.index, event);
        else
            press (hit, event);

        syncDeck();
        syncPresets();

        if (momentary)
        {
            fireHeld[static_cast<std::size_t> (note)] = { hit, true };
            pressed = {};
            drag = Drag::None;

            if (hit.zone == Zone::Pad)
                fireLastPlayed = note;
        }
        else
        {
            mouseUp (event);
        }

        editor.repaint();
    }

    void HardwareView::fireUp (int note)
    {
        auto& held = fireHeld[static_cast<std::size_t> (note)];

        if (! held.held)
            return;

        held.held = false;

        // Une seule note jouée à la fois : relâcher un pad plus ancien ne coupe pas le dernier.
        if (held.hit.zone == Zone::Pad)
        {
            if (note != fireLastPlayed)
                return;

            fireLastPlayed = -1;
            editor.releasePlayedKey();
        }
        else if (held.hit.zone == Zone::Fill)
        {
            editor.releaseFill();
        }
        else if (held.hit.zone == Zone::Rec && held.hit.index == 0)
        {
            editor.releaseRecKey();
        }

        editor.repaint();
    }

    void HardwareView::turnTempo (int delta)
    {
        if (editor.hostTempo)
            return;

        if (fireKnob != 1000 || fireKnobTicks == 0)
            ++fireMerge;

        fireKnob = 1000;
        fireKnobTicks = 30;
        editor.changeTempo (std::round (editor.shownTempo()) + delta, fireMerge);
        editor.repaint();
    }

    void HardwareView::turnKnob (int knob, int delta, bool fine)
    {
        if (fireKnob != knob || fireKnobTicks == 0) // nouveau geste : une étape d'annulation
        {
            ++fireMerge;
            fireKnobValue = editor.knobValue (knob);
        }

        fireKnob = knob;
        fireKnobTicks = 30;
        // Gardée à part : un réglage à crans arrondit, et de petits pas ne bougeraient jamais.
        fireKnobValue = juce::jlimit (0.0f, 1.0f, fireKnobValue + static_cast<float> (delta) / (fine ? 508.0f : 127.0f));
        editor.setKnobValue (knob, fireKnobValue, fireMerge);
        editor.repaint();
    }

    void HardwareView::fireTurn (int cc, int delta)
    {
        if (delta == 0)
            return;

        if (cc == 118) // SELECT : le tempo
        {
            turnTempo (delta);
            return;
        }

        if (cc < 16 || cc >= 20)
            return;

        // Quatre potards pour A à D ; avec MODE (ou ALT tenu) : E, F, niveau de piste, master.
        const int i = cc - 16;
        turnKnob ((fireBank ^ static_cast<int> (fireAlt)) == 0 ? kKnobFirstParam + i
                  : i < 2                                      ? kKnobFirstParam + 4 + i
                  : i == 2                                     ? kKnobLevel
                                                               : kKnobMaster,
                  delta, fireShift);
    }

    void HardwareView::fireMessage (const juce::MidiMessage& m)
    {
        if (m.isController()) // encodeurs sans fin : 1..63 en avant, 127..65 en arrière
        {
            const int value = m.getControllerValue();
            fireTurn (m.getControllerNumber(), value < 64 ? value : value - 128);
            return;
        }

        if (! m.isNoteOnOrOff())
            return;

        const bool down = m.isNoteOn();
        const int note = m.getNoteNumber(), pad = fire::padOfNote (note);

        if (note == fire::shiftKey || note == fire::altKey)
        {
            (note == fire::shiftKey ? fireShift : fireAlt) = down;
            return;
        }

        if (! down)
        {
            fireUp (note);
            return;
        }

        fireUp (note);
        const int shift = fireShift ? static_cast<int> (juce::ModifierKeys::shiftModifier) : 0;
        const int left = static_cast<int> (juce::ModifierKeys::leftButtonModifier);

        if (note >= 16 && note < 20) // un potard touché : l'écran dit lequel
        {
            const int i = note - 16;
            fireKnob = (fireBank ^ static_cast<int> (fireAlt)) == 0 ? kKnobFirstParam + i : i < 2 ? kKnobFirstParam + 4 + i : i == 2 ? kKnobLevel : kKnobMaster;
            fireKnobTicks = 60;
            fireKnobValue = editor.knobValue (fireKnob);
            return;
        }

        if (pad >= 0)
        {
            const int row = pad / fire::kColumns, column = pad % fire::kColumns;

            if (column < 8 && row < 2) // pistes : Maj : mute, ALT : solo, comme Maj et Ctrl sur les cases
            {
                fireDown (note, { Zone::Strip, row * 8 + column }, left | shift | (fireAlt ? static_cast<int> (juce::ModifierKeys::ctrlModifier) : 0), false);
            }
            else if (column < 8) // les 16 pads : ALT vaut le clic droit (choisir un pas)
            {
                const int flags = (fireAlt ? static_cast<int> (juce::ModifierKeys::rightButtonModifier) : left) | shift;
                fireDown (note, { Zone::Pad, (row - 2) * 8 + column }, flags, editor.presets->open ? false : pads() != Pads::Steps);
            }
            else if (const auto hit = fireKey (row * 8 + column - 8))
            {
                if (hit->zone == Zone::KeyMode) // TRACKS, TRIG, CHROM, SLICE, SLOT à la suite
                {
                    editor.applyTrigMode ((juce::jmax (-1, editor.trigMode()) + 1) % DecaTrackEditor::kNumTrigModes);
                    editor.repaint();
                }
                else
                {
                    const bool momentary = hit->zone == Zone::Fill || (hit->zone == Zone::Rec && hit->index == 0);
                    fireDown (note, *hit, left | shift, momentary);
                }
            }

            return;
        }

        if (note >= fire::mute1 && note < fire::mute1 + 4) // MUTE/SOLO : les quatre pistes autour de la choisie (ALT : les autres) ; Maj : solo
        {
            const int track = ((editor.selectedTrack / 4 * 4) ^ (fireAlt ? 4 : 0)) + note - fire::mute1;
            fireDown (note, { Zone::Strip, track }, left | static_cast<int> (fireShift ? juce::ModifierKeys::ctrlModifier : juce::ModifierKeys::shiftModifier), false);
        }
        else if (note == fire::patSong) // Maj : METRONOME, comme c'est écrit sur le Fire ; seul : PTN
            fireDown (note, { fireShift ? Zone::Click : Zone::KeyPtn, 0 }, left, false);
        else if (note == fire::play)
            fireDown (note, { Zone::Play, 0 }, left | shift, false);
        else if (note == fire::stop)
            fireDown (note, { Zone::Stop, 0 }, left | shift, false);
        else if (note == fire::rec) // touche ronde ; ALT : enregistrement en jouant
            fireDown (note, { Zone::Copy, 0 }, left | shift | (fireAlt ? static_cast<int> (juce::ModifierKeys::commandModifier) : 0), false);
        else if (note == fire::modeKey)
        {
            fireBank ^= 1;
            editor.showMessage (fireBank != 0 ? "FIRE KNOBS: E F LEVEL MASTER" : "FIRE KNOBS: A B C D");
        }
        else if (note == fire::noteKey)
            fireDown (note, { Zone::KeyChrom, 0 }, left | shift, false);
        else if (note == fire::drumKey)
        {
            editor.applyTrigMode (0);
            editor.repaint();
        }
        else if (note == fire::performKey)
            fireDown (note, { Zone::Fill, 0 }, left | shift, true);
        else if (note == fire::gridLeft || note == fire::gridRight)
        {
            if (fireAlt) // la page de boucle (touche PAGE) ; avec Maj : motif plus long
                fireDown (note, { Zone::StepPage, 0 }, left | shift, false);
            else // les pages de la piste : SRC, AMP, LFO, FX1, FX2, dans un sens ou dans l'autre
            {
                constexpr int kMain[] = { session::kSrcPage, session::kAmpPage, session::kLfoPage, session::kFx1Page, session::kFx1Page + 1 };
                int current = 0;

                for (int i = 0; i < 5; ++i)
                    if (session::pageKey (editor.page) == kMain[i])
                        current = i;

                fireDown (note, { Zone::Page, (current + (note == fire::gridLeft ? 4 : 1)) % 5 }, left, false);
            }
        }
    }
}
