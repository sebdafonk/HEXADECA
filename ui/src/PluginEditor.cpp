#include "PluginEditor.h"
#include "ImportOverlay.h"
#include "SetExportJob.h"
#include "MidiExportKey.h"
#include "PanelAssets.h"
#include "PluginProcessor.h"
#include "SampleBrowser.h"
#include "hardware/HardwareView.h"

#include <decatrack/core/session/ControlMapping.h>
#include <decatrack/core/session/PatternEditing.h>
#include <decatrack/core/session/FxMapping.h>

#include <cmath>

namespace decatrack
{
    namespace
    {
        constexpr int kDefaultWidth = 1170;
        constexpr int kMinWidth = 790;
        constexpr int kMaxWidth = 2600;
        constexpr int kTimerHz = 30;
        constexpr double kAspect = (double) ui::kBaseWidth / (double) ui::kBaseHeight;

        constexpr float kMeterFloorDb = -60.0f;   // bas du vu-mètre
        constexpr float kMeterFallPerTick = 0.015f; // retombée : ~27 dB/s à 30 Hz
        constexpr int kClipHoldTicks = kTimerHz * 2;

        int heightFor (int width) noexcept { return juce::roundToInt ((double) width / kAspect); }

        // La largeur mémorisée est celle de la façade (sans les joues) : ses réglages gardent leur taille.
        constexpr float kWindowPerContent = ui::kBaseWidth / ui::kContentWidth;

        float meterHeight (float peak) noexcept
        {
            if (! (peak > 0.0f))
                return 0.0f;

            const float db = 20.0f * std::log10 (peak);
            return juce::jlimit (0.0f, 1.0f, (db - kMeterFloorDb) / -kMeterFloorDb);
        }
    }

    DecaTrackEditor::DecaTrackEditor (DecaTrackProcessor& p)
        : AudioProcessorEditor (p), processor (p)
    {
        setOpaque (true); // la grille couvre toute la fenêtre
        setWantsKeyboardFocus (true);

        // Dernière taille : celle de cette instance, sinon celle mémorisée. Lue avant les limites,
        // qui peuvent redimensionner.
        const int stored = processor.editorWidth > 0 ? processor.editorWidth : processor.getSettings().editorWidth();

        noteRecordQuantize = processor.getSettings().recordQuantize();
        ui::setAccent (juce::Colour::fromString (processor.getSettings().accentColour()));
        ui::setLightMetal (processor.getSettings().lightMetal());
        setResizable (true, true);
        setResizeLimits (kMinWidth, heightFor (kMinWidth), kMaxWidth, heightFor (kMaxWidth));
        getConstrainer()->setFixedAspectRatio (kAspect);

        refreshProject();
        refreshSample();
        refreshTransport();
        refreshCrossfader();
        restoreFreeze();
        browser = std::make_unique<ui::SampleBrowser>();
        hardwareView = std::make_unique<ui::HardwareView> (*this);
        addAndMakeVisible (*hardwareView);
        addMidiExportKey();
        setHardwarePanel (! processor.getSettings().startOnGrid()); // la façade à chaque ouverture

        int width = juce::roundToInt ((float) (stored > 0 ? stored : kDefaultWidth) * kWindowPerContent);

        if (const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        {
            constexpr int kTitleAndTaskbar = 100;
            width = juce::jmin (width, juce::roundToInt (((double) display->userBounds.getHeight() - kTitleAndTaskbar) * kAspect));
        }

        width = juce::jlimit (kMinWidth, kMaxWidth, width);
        setSize (width, heightFor (width));
        hardwareView->showOctaListIfNeeded(); // mode Octatrack : ce qui reste à corriger

        for (int knob = 0; knob < control::kNumKnobTargets; ++knob)
            processor.getMidiRemote().takeKnob (knob); // CC reçus fenêtre fermée : périmés

        processor.getMidiRemote().takeLearned();
        warnMissingSamples(); // projet rappelé par l'hôte dont des fichiers ont disparu
        for (render::KeyboardNote stale; processor.getEngine().popKeyboardNote (stale);) {} // jouées fenêtre fermée
        startTimerHz (kTimerHz);
    }

    DecaTrackEditor::~DecaTrackEditor()
    {
        stopTimer();
        importOverlay.reset(); // fenêtre fermée pendant un import : abandonné
        setExport.reset();     // idem pour l'export du Set
        processor.getSettings().setEditorWidth (juce::roundToInt ((float) getWidth() / kWindowPerContent));
        releasePlayedKey(); // éditeur fermé touche enfoncée
        closeBrowser();     // et la pré-écoute s'arrête
        endPreview();       // celle d'un preset ou d'un kit aussi
        processor.getEngine().setKeyboard ({ processor.keyboardChannel(), selectedTrack, render::KeyboardAction::Chrom, 0,
                                             processor.autoChannel() });
        processor.getEngine().setRecordTrack (-1);
        cancelMidiLearn();
    }

    void DecaTrackEditor::resized()
    {
        scale = (float) getWidth() / ui::kBaseWidth;
        processor.editorWidth = juce::roundToInt ((float) getWidth() / kWindowPerContent);

        if (hardwareView != nullptr) // les limites redimensionnent avant sa création
            hardwareView->setBounds (getLocalBounds());

        if (midiExport != nullptr)
            midiExport->moveTo (ui::HardwareView::midiKeyBounds(), scale);

        if (importOverlay != nullptr)
            importOverlay->setBounds (getLocalBounds());
    }

    // ---- État lu dans le moteur ----------------------------------------------------------------

    const model::Pattern& DecaTrackEditor::pattern() const
    {
        const auto ref = editRef();
        return project.pattern (ref.bank, ref.pattern);
    }

    const model::TrackSound& DecaTrackEditor::sound (int track) const
    {
        const auto ref = editRef();
        return project.partForPattern (ref.bank, ref.pattern).track (track);
    }

    int DecaTrackEditor::trackLength() const { return pattern().trackLength (selectedTrack); }

    int DecaTrackEditor::playingStep() const
    {
        return playing ? session::playingStep (pattern(), selectedTrack, trackTicks[(size_t) selectedTrack]) : -1;
    }

    void DecaTrackEditor::refreshProject()
    {
        auto& engine = processor.getEngine();
        const auto revision = engine.revision();

        if (projectLoaded && revision == projectRevision)
            return;

        project = engine.project();
        projectRevision = revision;
        projectLoaded = true;
        refreshProjectTitle();
        updateShownPattern(); // à l'arrêt, la sélection montre aussitôt le pattern choisi
        syncFx1Page();

        // La longueur a pu changer (undo, état de l'hôte) : la page de pas reste dans le pattern.
        stepPage = juce::jlimit (0, session::stepPageCount (trackLength()) - 1, stepPage);
        validateLockStep();
        repaint();
    }

    int DecaTrackEditor::fx1Page() const
    {
        if (model::isMidiMachine (sound (selectedTrack).machine)) // CTRL1 à la place de FX1
            return session::kFx1Page;

        const int choice = session::fx1Choice (sound (selectedTrack));

        if (choice == session::kFx1Filter)
            return session::kAmpFilterPage;

        return choice == session::kFx1Eq ? session::kAmpEqPage : session::kFx1Page;
    }

    void DecaTrackEditor::syncFx1Page()
    {
        if (page == session::kFx1Page || page == session::kAmpFilterPage || page == session::kAmpEqPage)
            page = fx1Page();
    }

    void DecaTrackEditor::refreshProjectTitle()
    {
        projectTitle = project.name.empty() ? juce::String ("Untitled")
                                            : juce::String::fromUTF8 (project.name.data(), (int) project.name.size());

        if (processor.getEngine().projectModified())
            projectTitle << " *";

        repaint();
    }

    void DecaTrackEditor::refreshSample()
    {
        const auto& s = sound (selectedTrack);
        const bool streamed = s.machine == model::MachineType::Static;
        const int slot = s.machine == model::MachineType::Flex || streamed ? currentSlot() : -1;
        const int shown = slot < 0 ? -1 : slot + (streamed ? kNumFlexSlots + kNumRecorderSlots : 0);
        const auto version = processor.getEngine().samplesVersion();

        if (shown == shownSlot && version == shownSamplesVersion)
            return;

        shownSlot = shown;
        shownSamplesVersion = version;
        const auto kind = streamed ? sample::SlotKind::Static : sample::SlotKind::Flex;
        slotStatus = model::isValidFlexSlot (slot) ? processor.getEngine().sampleStatus (kind, slot) : sample::SlotStatus {};
        repaint();
    }

    void DecaTrackEditor::refreshTransport()
    {
        const auto t = processor.getTransportDisplay();

        if (t.playing && ! playing)
            manualStepPage = false; // nouvelle lecture : la page suit de nouveau le pas joué

        const bool changed = t.playing != playing || t.tick != tick || t.trackTicks != trackTicks || t.bpm != bpm || t.hostTransport != hostTransport || t.hostTempo != hostTempo
                             || t.pattern != playingPattern || t.chainPosition != chainEntry || t.changePending != changePending;
        playingPattern = t.pattern;
        chainEntry = t.chainPosition;
        changePending = t.changePending;
        playing = t.playing;
        tick = t.tick;
        trackTicks = t.trackTicks;
        bpm = t.bpm;
        hostTransport = t.hostTransport;
        hostTempo = t.hostTempo;

        countInShown = t.countInBars;

        if (t.countInBars > 0)
            showMessage ("COUNT -" + juce::String (t.countInBars));
        updateShownPattern();

        const int step = playingStep();
        if (step >= 0 && ! manualStepPage)
            stepPage = session::pageOfStep (step);

        if (changed)
            repaint();

        refreshOneShots();
    }

    void DecaTrackEditor::updateMeters()
    {
        auto& meters = processor.getMeters();
        bool changed = false;

        for (int m = 0; m < mix::MixerMeters::kNumMeters; ++m)
        {
            const auto peak = meters.takePeak (m);
            const float target = meterHeight (juce::jmax (peak.left, peak.right));
            auto& level = meterLevels[(size_t) m];
            const float next = juce::jmax (target, level - kMeterFallPerTick);
            changed = changed || std::abs (next - level) > 0.001f;
            level = next;

            auto& hold = clipHold[(size_t) m];
            if (meters.clipped (m))
            {
                meters.clearClip (m);
                changed = changed || hold == 0;
                hold = kClipHoldTicks;
            }
            else if (hold > 0 && --hold == 0)
            {
                changed = true;
            }
        }

        if (changed)
            repaint();
    }

    void DecaTrackEditor::timerCallback()
    {
        takeRecordedNotes();
        takeKeyboardNotes();

        if (hardwareView->pollMenu()) // Maj relâchée : le mode du menu s'applique
            repaint();
        syncHeldLock();
        publishKeyboard();
        refreshProject();
        refreshSample();
        refreshPlayheads();
        refreshTransport();
        refreshCrossfader();
        refreshLooper();
        refreshRecorder();
        refreshTracks();
        refreshMidi();
        refreshRecShortcuts();
        refreshBrowser();
        updateMeters();
        hardwareView->fireTick();
        hardwareView->slTick();

        ++blinkTicks;

        // Le clavier ou un contrôleur ferment aussi le mixer, les slots, l'éditeur de sample.
        hardwareView->syncDeck();
            hardwareView->syncPresets();
            syncPoolRows();

        // Standalone : les touches des pas marchent sans avoir d'abord cliqué dans la fenêtre.
        constexpr int kFocusTries = 60;

        if (focusTicks < kFocusTries && processor.wrapperType == juce::AudioProcessor::wrapperType_Standalone && isShowing())
        {
            grabKeyboardFocus();
            focusTicks = hasKeyboardFocus (true) ? kFocusTries : focusTicks + 1;
        }


        if (changePending && blinkTicks % 8 == 0) // le pattern en attente clignote
            repaint();

        if (messageTicks > 0 && --messageTicks == 0)
        {
            message.clear();
            repaint();
        }

        if (++pollCounter >= 15) // l'hôte peut activer ou couper les sorties séparées à tout moment
        {
            pollCounter = 0;
            for (int t = 0; t < kNumTracks; ++t)
            {
                const auto* bus = processor.getBus (false, trackOutputBus (t));
                const bool active = bus != nullptr && bus->isEnabled();
                if (active != busActive[(size_t) t])
                    repaint();
                busActive[(size_t) t] = active;
            }
        }
    }

    // ---- Affichage ------------------------------------------------------------------------------
}
