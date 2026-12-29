#include "InspectorView.h"
#include "GridStyle.h"
#include "OctaStyle.h"
#include "PluginEditor.h"
#include "PluginProcessor.h"

// Inspecteur : le mixer (touche MIX). Une colonne par piste : balance, routage, prise de la sortie
// séparée, envoi à la sortie Cue (CUE), canal MIDI, MIDI IN (Maj : toutes les pistes), longueur, swing et vitesse propres de la piste ;
// en haut, niveau et prise du bus Cue, volume et écoute directe des entrées, swing, échelle et chaînage du pattern
// (CHAIN après N pas, INF : longueur maîtresse infinie), et clavier MIDI (KEYS).
namespace decatrack::ui
{
    using grid::font;
    using grid::lcd;
    using grid::mono;
    using grid::text;

    namespace
    {
        constexpr float kPixelsPerNotch = 5.0f;
        const char* const kRoutings[model::kNumTrackRoutings] = { "AUTO", "MAIN", "SEP", "BOTH" };
        const char* const kScales[model::kNumPatternScales] = { "1/8x", "1/4x", "1/2x", "3/4x", "1x", "3/2x", "2x" };

        juce::Rectangle<float> column (int t) noexcept
        {
            const float width = 1264.0f / (float) kTracksPerGroup; // un lot de 8 pistes à la fois
            return { 18.0f + (float) (t % kTracksPerGroup) * width + 6.0f, 248.0f, width - 12.0f, 216.0f };
        }

        juce::Rectangle<float> balance (int t) noexcept { return { column (t).getCentreX() - 19.0f, 274.0f, 38.0f, 38.0f }; }
        juce::Rectangle<float> routeKey (int t) noexcept { return column (t).withY (340.0f).withHeight (28.0f); }
        // Rangée du milieu : CUE à gauche, prise de la sortie séparée à droite.
        juce::Rectangle<float> cueKey (int t) noexcept { return column (t).withY (374.0f).withHeight (28.0f).withTrimmedRight (column (t).getWidth() * 0.54f + 2.0f); }
        juce::Rectangle<float> tapKey (int t) noexcept { return column (t).withY (374.0f).withHeight (28.0f).withTrimmedLeft (column (t).getWidth() * 0.46f); }
        juce::Rectangle<float> cueLevelBox() noexcept { return { 18.0f, 212.0f, 130.0f, 30.0f }; }
        juce::Rectangle<float> cueTapKey() noexcept { return { 156.0f, 212.0f, 110.0f, 30.0f }; }
        juce::Rectangle<float> channelBox (int t) noexcept { return column (t).withY (408.0f).withHeight (26.0f).withTrimmedRight (46.0f); }
        juce::Rectangle<float> midiInKey (int t) noexcept { return column (t).withY (408.0f).withHeight (26.0f).withTrimmedLeft (column (t).getWidth() - 43.0f); }
        // Dernière rangée : longueur, swing, puis vitesse de la piste.
        juce::Rectangle<float> lengthBox (int t) noexcept { return { column (t).getX(), 438.0f, 42.0f, 26.0f }; }
        juce::Rectangle<float> trackSwingBox (int t) noexcept { return { column (t).getX() + 44.0f, 438.0f, 40.0f, 26.0f }; }
        juce::Rectangle<float> speedBox (int t) noexcept { return { column (t).getX() + 86.0f, 438.0f, column (t).getWidth() - 86.0f, 26.0f }; }
        constexpr int kFollowSwing = model::kMinSwing - 1; // cran sous 50 : la piste suit le pattern
        // Entrées A B et C D : volume (rangée du haut) et écoute directe vers le mix principal (en dessous).
        juce::Rectangle<float> inputGainBox (int pair) noexcept { return { 276.0f + 108.0f * (float) pair, 212.0f, 104.0f, 14.0f }; }
        juce::Rectangle<float> inputDirectBox (int pair) noexcept { return { 276.0f + 108.0f * (float) pair, 228.0f, 104.0f, 14.0f }; }
        // Mode Octatrack : « AUDIO 1-8 » et « MIDI 1-8 » prennent de la place à la touche KEYS.
        juce::Rectangle<float> groupBox (int group, bool octa) noexcept
        {
            return octa ? juce::Rectangle<float> { 1052.0f + 77.0f * (float) group, 212.0f, 74.0f, 30.0f }
                        : juce::Rectangle<float> { 1088.0f + 58.0f * (float) group, 212.0f, 56.0f, 30.0f };
        }
        const char* pairName (int pair) noexcept { return pair == 0 ? "AB" : "CD"; }

        juce::String inputGainText (int pair, float unit)
        {
            const float gain = model::inputGainFromUnit (unit);
            return "GAIN " + juce::String (pairName (pair)) + (gain < 0.0005f ? juce::String (" -inf")
                                         : " " + juce::String (20.0f * std::log10 (gain), 1, false) + " dB");
        }

        juce::Rectangle<float> swingBox() noexcept { return { 490.0f, 212.0f, 108.0f, 30.0f }; }
        juce::Rectangle<float> scaleKey() noexcept { return { 602.0f, 212.0f, 96.0f, 30.0f }; }
        // Chaînage du pattern : après N pas (0 : à la fin), et longueur maîtresse infinie.
        juce::Rectangle<float> chainBox() noexcept { return { 704.0f, 212.0f, 84.0f, 30.0f }; }
        juce::Rectangle<float> infiniteKey() noexcept { return { 792.0f, 212.0f, 52.0f, 30.0f }; }
        juce::Rectangle<float> keyboardKey (bool octa) noexcept { return { 892.0f, 212.0f, octa ? 156.0f : 190.0f, 30.0f }; }

        // Clavier MIDI : canaux des pistes et AUTO CHANNEL.
        juce::String keyboardText (int channel, int autoChannel)
        {
            const auto automatic = "AUTO " + juce::String (autoChannel);

            if (channel == render::KeyboardSetup::kTrackChannels)
                return autoChannel > 0 ? "TRACK CH + " + automatic : juce::String ("KEYS: TRACK CH");

            return autoChannel > 0 ? "KEYS: " + automatic : juce::String ("KEYS OFF");
        }
    }

    template <typename Fn>
    void InspectorView::editMix (int track, const char* what, Fn&& change)
    {
        editor.processor.editProject (std::string (what) + " T" + std::to_string (track + 1), [&] (model::Project& p)
        {
            auto mix = p.trackMix (track);
            change (mix);
            p.setTrackMix (track, mix);
        }, mergeId);
        editor.refreshProject();
    }

    void InspectorView::pressMixer (juce::Point<float> pos, bool shift)
    {
        const auto ref = editor.editRef();
        ++mergeId;
        dragStartY = pos.y;

        if (headerKey (Zone::StripDone).contains (pos))
            mixerShown = false;
        else if (keyboardKey (editor.project.octatrack).contains (pos))
            editor.showKeyboardMenu (onScreen (keyboardKey (editor.project.octatrack)));
        else if (cueLevelBox().contains (pos))
        {
            drag = Drag::CueLevel;
            dragStartValue = editor.project.cueLevelDb;
        }
        else if (inputGainBox (0).contains (pos) || inputGainBox (1).contains (pos))
        {
            drag = Drag::InputGain;
            dragPair = inputGainBox (1).contains (pos) ? 1 : 0;
            dragStartValue = editor.project.inputGain[(size_t) dragPair];
        }
        else if (inputDirectBox (0).contains (pos) || inputDirectBox (1).contains (pos))
        {
            drag = Drag::InputDirect;
            dragPair = inputDirectBox (1).contains (pos) ? 1 : 0;
            dragStartValue = editor.project.inputDirect[(size_t) dragPair];
        }
        else if (cueTapKey().contains (pos))
        {
            editor.processor.editProject ("Cue tap", [] (model::Project& p) { p.cuePostFader = ! p.cuePostFader; });
            editor.refreshProject();
        }
        else if (swingBox().contains (pos))
        {
            drag = Drag::Swing;
            dragStartValue = (float) editor.pattern().swing;
        }
        else if (chainBox().contains (pos))
        {
            drag = Drag::ChainAfter;
            dragStartValue = (float) editor.pattern().chainAfter;
        }
        else if (infiniteKey().contains (pos))
        {
            editor.processor.editProject ("Infinite length", [&] (model::Project& p)
            { auto& pattern = p.editPattern (ref.bank, ref.pattern); pattern.setInfinite (! pattern.infinite); });
            editor.refreshProject();
        }
        else if (scaleKey().contains (pos))
        {
            const int next = ((int) editor.pattern().scale + 1) % model::kNumPatternScales;
            editor.processor.editProject ("Scale", [&] (model::Project& p)
            { p.editPattern (ref.bank, ref.pattern).setScale (static_cast<model::PatternScale> (next)); });
            editor.refreshProject();
        }

        for (int group = 0; group < kNumTrackGroups; ++group)
            if (groupBox (group, editor.project.octatrack).contains (pos))
            {
                editor.trackGroup = group;
                return;
            }

        const int first = editor.firstShownTrack(), last = juce::jmin (kNumTracks, first + kTracksPerGroup);

        for (int t = first; t < last; ++t)
        {
            const auto& mix = editor.project.trackMix (t);
            pressed = { Zone::None, t };

            if (balance (t).expanded (6.0f).contains (pos))
            {
                drag = Drag::Balance;
                dragStartValue = mix.balance;
                return;
            }

            if (routeKey (t).contains (pos))
                editMix (t, "Routing", [] (model::TrackMix& m)
                { m.routing = static_cast<model::TrackRouting> (((int) m.routing + 1) % model::kNumTrackRoutings); });
            else if (cueKey (t).contains (pos))
                editMix (t, "Cue", [] (model::TrackMix& m) { m.cue = ! m.cue; });
            else if (tapKey (t).contains (pos))
                editMix (t, "Tap", [] (model::TrackMix& m)
                { m.tap = m.tap == model::SeparateTap::PostFader ? model::SeparateTap::PreFader : model::SeparateTap::PostFader; });
            else if (midiInKey (t).contains (pos))
            {
                const bool on = ! editor.project.trackMidiInput (t);
                editor.processor.editProject (shift ? std::string ("MIDI IN all tracks") : "MIDI IN T" + std::to_string (t + 1),
                                              [&] (model::Project& p)
                {
                    for (int other = 0; other < kNumTracks; ++other)
                        if (shift || other == t)
                            p.setTrackMidiInput (other, on);
                });
                editor.refreshProject();
            }
            else if (channelBox (t).contains (pos))
            {
                drag = Drag::Channel;
                dragStartValue = (float) editor.project.trackMidiChannel (t);
                return;
            }
            else if (trackSwingBox (t).contains (pos))
            {
                drag = Drag::TrackSwing;
                const int own = editor.pattern().tracks[(size_t) t].swing;
                dragStartValue = (float) (own == model::kFollowPatternSwing ? kFollowSwing : own);
                return;
            }
            else if (lengthBox (t).contains (pos))
            {
                drag = Drag::Length;
                dragStartValue = (float) editor.pattern().tracks[(size_t) t].length;
                return;
            }
            else if (speedBox (t).contains (pos))
            {
                drag = Drag::TrackScale;
                dragStartValue = (float) editor.pattern().tracks[(size_t) t].scale; // -1 : celle du pattern
                return;
            }
        }
    }

    void InspectorView::dragMixer (juce::Point<float> pos)
    {
        const float rise = dragStartY - pos.y;
        const int notches = juce::roundToInt (rise / kPixelsPerNotch);
        const int track = pressed.panel;
        const auto ref = editor.editRef();

        if (drag == Drag::Balance)
            editMix (track, "Balance", [&] (model::TrackMix& m) { m.setBalance (dragStartValue + rise * 0.01f); });
        else if (drag == Drag::CueLevel) // 0,5 dB par cran
            editor.processor.editProject ("Cue level", [&] (model::Project& p)
            { p.setCueLevel (dragStartValue + 0.5f * (float) notches); }, mergeId);
        else if (drag == Drag::InputGain) // 1/64 par cran
            editor.processor.editProject ("Input gain", [&] (model::Project& p)
            { p.setInputGain (dragPair, dragStartValue + (float) notches / 64.0f); }, mergeId);
        else if (drag == Drag::InputDirect)
            editor.processor.editProject ("Input direct", [&] (model::Project& p)
            { p.setInputDirect (dragPair, dragStartValue + (float) notches / 64.0f); }, mergeId);
        else if (drag == Drag::ChainAfter)
            editor.processor.editProject ("Chain after", [&] (model::Project& p)
            { p.editPattern (ref.bank, ref.pattern).setChainAfter ((int) dragStartValue + notches); }, mergeId);
        else if (drag == Drag::TrackScale) // sous x1/8 : celle du pattern
            editor.processor.editProject ("Speed T" + std::to_string (track + 1), [&] (model::Project& p)
            { p.editPattern (ref.bank, ref.pattern).setTrackScale (track, juce::jlimit (model::kFollowPatternScale, model::kNumPatternScales - 1, (int) dragStartValue + notches)); }, mergeId);
        else if (drag == Drag::Swing)
            editor.processor.editProject ("Swing", [&] (model::Project& p)
            { p.editPattern (ref.bank, ref.pattern).setSwing ((int) dragStartValue + notches); }, mergeId);
        else if (drag == Drag::TrackSwing) // sous 50 : suit le swing du pattern
            editor.processor.editProject ("Swing T" + std::to_string (track + 1), [&] (model::Project& p)
            { p.editPattern (ref.bank, ref.pattern).setTrackSwing (track, juce::jlimit (kFollowSwing, model::kMaxSwing, (int) dragStartValue + notches)); }, mergeId);
        else if (drag == Drag::Channel)
            editor.processor.editProject ("MIDI channel T" + std::to_string (track + 1), [&] (model::Project& p)
            { p.setTrackMidiChannel (track, (int) dragStartValue + notches); }, mergeId);
        else if (drag == Drag::Length) // 0 : suit la longueur du pattern
            editor.processor.editProject ("Track length T" + std::to_string (track + 1), [&] (model::Project& p)
            { p.editPattern (ref.bank, ref.pattern).setTrackLength (track, juce::jlimit (0, model::kMaxSteps, (int) dragStartValue + notches)); }, mergeId);

        editor.refreshProject();
    }

    void InspectorView::resetMixer (juce::Point<float> pos)
    {
        const auto ref = editor.editRef();
        ++mergeId;

        if (swingBox().contains (pos))
            editor.processor.editProject ("Swing", [&] (model::Project& p)
            { p.editPattern (ref.bank, ref.pattern).setSwing (model::kMinSwing); });
        else if (cueLevelBox().contains (pos)) // double-clic : 0 dB
            editor.processor.editProject ("Cue level", [] (model::Project& p) { p.setCueLevel (0.0f); });
        else if (chainBox().contains (pos)) // double-clic : à la fin du pattern
            editor.processor.editProject ("Chain after", [&] (model::Project& p) { p.editPattern (ref.bank, ref.pattern).setChainAfter (0); });

        for (int pair = 0; pair < kNumInputPairs; ++pair)
        {
            if (inputGainBox (pair).contains (pos))
                editor.processor.editProject ("Input gain", [&] (model::Project& p) { p.setInputGain (pair, 0.5f); });
            else if (inputDirectBox (pair).contains (pos))
                editor.processor.editProject ("Input direct", [&] (model::Project& p) { p.setInputDirect (pair, 0.0f); });
        }

        for (int t = editor.firstShownTrack(); t < juce::jmin (kNumTracks, editor.firstShownTrack() + kTracksPerGroup); ++t)
        {
            if (balance (t).expanded (6.0f).contains (pos))
                editMix (t, "Balance", [] (model::TrackMix& m) { m.setBalance (0.0f); });
            else if (channelBox (t).contains (pos)) // double-clic : le numéro de la piste
                editor.processor.editProject ("MIDI channel T" + std::to_string (t + 1), [&] (model::Project& p)
                { p.setTrackMidiChannel (t, defaultTrackMidiChannel (t)); });
            else if (trackSwingBox (t).contains (pos)) // double-clic : suit le pattern
                editor.processor.editProject ("Swing T" + std::to_string (t + 1), [&] (model::Project& p)
                { p.editPattern (ref.bank, ref.pattern).setTrackSwing (t, model::kFollowPatternSwing); });
            else if (lengthBox (t).contains (pos))
                editor.processor.editProject ("Track length T" + std::to_string (t + 1), [&] (model::Project& p)
                { p.editPattern (ref.bank, ref.pattern).setTrackLength (t, model::kFollowPatternLength); });
            else if (speedBox (t).contains (pos)) // double-clic : la vitesse du pattern
                editor.processor.editProject ("Speed T" + std::to_string (t + 1), [&] (model::Project& p)
                { p.editPattern (ref.bank, ref.pattern).setTrackScale (t, model::kFollowPatternScale); });
        }

        editor.refreshProject();
    }

    void InspectorView::drawMixer (juce::Graphics& g) const
    {
        const auto& pattern = editor.pattern();
        lcd (g, swingBox());
        text (g, "SWING " + juce::String (pattern.swing) + " %", swingBox(), mono (13.0f, true), colours::lcdInk);
        drawKey (g, { ControlKind::Key, scaleKey(), "SCALE " + juce::String (kScales[(int) pattern.scale]), {}, -1 }, {});
        lcd (g, chainBox());
        text (g, pattern.chainAfter == 0 ? juce::String ("CHAIN END") : "CHAIN " + juce::String (pattern.chainAfter), chainBox(),
              mono (12.0f, pattern.chainAfter != 0), pattern.chainAfter != 0 ? colours::accent : colours::lcdInk);
        KeyLook infiniteLook;
        infiniteLook.glow = pattern.infinite ? 1.0f : 0.0f;
        drawKey (g, { ControlKind::Key, infiniteKey(), "INF", {}, -1 }, infiniteLook);
        lcd (g, cueLevelBox());
        text (g, editor.project.cueLevelDb <= model::kMixLevelMinDb ? juce::String ("CUE -inf dB")
                                                                       : "CUE " + juce::String (editor.project.cueLevelDb, 1) + " dB",
              cueLevelBox(), mono (13.0f, true), colours::lcdInk);
        for (int pair = 0; pair < kNumInputPairs; ++pair)
        {
            lcd (g, inputGainBox (pair));
            text (g, inputGainText (pair, editor.project.inputGain[(size_t) pair]), inputGainBox (pair), mono (10.0f), colours::lcdInk);
            lcd (g, inputDirectBox (pair));
            text (g, "DIR " + juce::String (pairName (pair)) + " " + juce::String (juce::roundToInt (editor.project.inputDirect[(size_t) pair] * 127.0f)),
                  inputDirectBox (pair), mono (10.0f), colours::lcdInk);
        }

        drawKey (g, { ControlKind::Key, cueTapKey(), editor.project.cuePostFader ? "CUE POST" : "CUE PRE", {}, -1 }, {});
        text (g, "MIXER", { 848, 212, 44, 30 }, mono (13.0f, true), colours::teal, juce::Justification::centredLeft);
        drawKey (g, { ControlKind::Key, keyboardKey (editor.project.octatrack), keyboardText (editor.processor.keyboardChannel(), editor.processor.autoChannel()), {}, -1 }, {});

        for (int group = 0; group < kNumTrackGroups; ++group)
        {
            KeyLook look;
            look.glow = group == editor.trackGroup ? 1.0f : 0.0f;
            const int from = group * kTracksPerGroup;
            auto name = juce::String (from + 1) + "-" + juce::String (juce::jmin (kNumTracks, from + kTracksPerGroup));

            if (editor.project.octatrack)
                name = model::isOctaMidiTrack (from) ? "MIDI 1-8" : "AUDIO 1-8";

            drawKey (g, { ControlKind::Key, groupBox (group, editor.project.octatrack), name, {}, -1 }, look);
        }

        drawKey (g, { ControlKind::Key, headerKey (Zone::StripDone), "DONE", {}, -1, Icon::None, true }, {});

        for (int t = editor.firstShownTrack(); t < juce::jmin (kNumTracks, editor.firstShownTrack() + kTracksPerGroup); ++t)
        {
            const auto& mix = editor.project.trackMix (t);
            const float bal = mix.balance;
            auto title = "T" + juce::String (t + 1);

            if (editor.project.octatrack && model::isOctaMidiTrack (t))
                title << "  MIDI " << juce::String (t - model::kOctaAudioTracks + 1);
            else if (editor.project.octatrack && editor.project.isMaster (t))
                title << "  MASTER";

            const bool wrong = ! editor.project.allowsMachine (t, editor.sound (t).machine);
            const auto plain = editor.project.octatrack && model::isOctaMidiTrack (t) ? octa::blue : colours::label;
            text (g, wrong ? title + "  !" : title, column (t).withHeight (16.0f), font (12.0f, true),
                  wrong ? octa::red : t == editor.selectedTrack ? colours::teal : plain);
            drawKnob (g, { ControlKind::Knob, balance (t), {}, {}, -1 }, 0.5f + 0.5f * bal);
            text (g, bal == 0.0f ? juce::String ("C") : (bal < 0.0f ? "L " : "R ") + juce::String (juce::roundToInt (std::abs (bal) * 100.0f)),
                  column (t).withY (318.0f).withHeight (16.0f), mono (11.0f), colours::lcdInk);
            drawKey (g, { ControlKind::Key, routeKey (t), kRoutings[(int) mix.routing], {}, -1 }, {});
            KeyLook cueLook;
            cueLook.light = colours::accent;
            cueLook.glow = mix.cue ? 1.0f : 0.0f;
            drawKey (g, { ControlKind::Key, cueKey (t), "CUE", {}, -1 }, cueLook);
            drawKey (g, { ControlKind::Key, tapKey (t), mix.tap == model::SeparateTap::PreFader ? "PRE" : "POST", {}, -1 }, {});
            lcd (g, channelBox (t));
            text (g, "CH " + juce::String (editor.project.trackMidiChannel (t)), channelBox (t), mono (12.0f), colours::lcdInk);
            KeyLook midiIn;
            midiIn.glow = editor.project.trackMidiInput (t) ? 1.0f : 0.0f;
            drawKey (g, { ControlKind::Key, midiInKey (t), "IN", {}, -1 }, midiIn);
            lcd (g, lengthBox (t));
            const int own = pattern.tracks[(size_t) t].length;
            text (g, own == 0 ? juce::String ("LEN =") : "LEN " + juce::String (own), lengthBox (t), mono (11.0f, own != 0),
                  own == 0 ? colours::lcdInk.withAlpha (0.55f) : colours::accent);
            lcd (g, trackSwingBox (t));
            const int swing = pattern.tracks[(size_t) t].swing;
            text (g, swing == 0 ? juce::String ("SW =") : "SW " + juce::String (swing), trackSwingBox (t), mono (11.0f, swing != 0),
                  swing == 0 ? colours::lcdInk.withAlpha (0.55f) : colours::accent);
            lcd (g, speedBox (t));
            const bool ownSpeed = ! pattern.followsScale (t);
            text (g, ownSpeed ? juce::String (kScales[(int) pattern.trackScale (t)]) : juce::String ("="), speedBox (t),
                  mono (10.0f, ownSpeed), ownSpeed ? colours::accent : colours::lcdInk.withAlpha (0.55f));
        }
    }
}
