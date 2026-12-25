#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <decatrack/core/session/ControlMapping.h>
#include <decatrack/core/session/PatternEditing.h>

// Gestes des touches (pas, pistes, page de pas, transport, tap tempo, undo) ; clavier : EditorInput.cpp.
namespace decatrack
{
    namespace
    {
        constexpr std::uint64_t kTapMergeId = 1; // taps successifs : une seule étape d'undo
        juce::String utf8 (const char* text) { return juce::String (juce::CharPointer_UTF8 (text)); }
        juce::String fromUtf8 (const std::string& text) { return juce::String::fromUTF8 (text.data(), (int) text.size()); }
        std::string trackLabel (const char* what, int track) { return std::string (what) + " T" + std::to_string (track + 1); }
    }

    // ---- Touches ----------------------------------------------------------------------------------

    // Une « touche de pas » : case de la grille (Maj) ou touche d'un mode de jeu (bande, clavier).
    void DecaTrackEditor::pressStep (int key, bool shift)
    {
        const int step = stepPage * ui::kNumSteps + key;
        const int track = selectedTrack;
        const auto ref = editRef();

        if (picking()) // façade, PTN ou BANK
        {
            pressPickKey (key);
            return;
        }

        if (delayControl()) // freeze tenu : la touche choisit la longueur de la boucle
        {
            pressFreezeStep (key);
            return;
        }

        // Sans REC (ou en jouant), la touche joue.
        if (playsPads() && ! chaining() && ! inSceneMode())
        {
            if (stepMode == StepMode::Slots) // liste des slots ouverte
                pressSlotStep (key);
            else if (inPlayMode())
                pressPlayKey (key);
            else if (key < kNumTracks)
                pressTrigPad (key);
        }
        else if (shift) // le pattern finit sur ce pas
        {
            processor.editProject ("Length", [&] (model::Project& p) { session::setPatternLength (p, ref, step + 1); });
            showMessage ("LEN " + juce::String (step + 1));
        }
        else if (chaining())
        {
            pressChainStep (key);
            return;
        }
        else if (inSceneMode())
        {
            pressSceneStep (key);
            return;
        }
        else if (stepMode == StepMode::Record) // trigs d'enregistrement (EditorRecorders.cpp)
            toggleRecordStep (step);
        else if (stepMode == StepMode::Slots)
            pressSlotStep (key);
        else if (step < trackLength())
            processor.editProject (trackLabel ("Trig", track), [&] (model::Project& p) { session::toggleTrig (p, ref, track, step); });

        refreshProject();
    }

    void DecaTrackEditor::pressTrack (int track, bool shift)
    {
        if (shift) // Maj + piste : mute audio de la piste (mixeur)
        {
            processor.editProject (trackLabel ("Mute", track),
                                   [&] (model::Project& p) { session::toggleTrackMute (p, track); });
            refreshProject();
            showMessage ("T" + juce::String (track + 1) + (project.trackMix (track).mute ? " MUTE" : " ON"));
            return;
        }

        if (delayControl()) // freeze tenu : la touche choisit les pistes gelées
        {
            pressFreezeTrack (track);
            return;
        }

        if (track != selectedTrack)
        {
            cancelStepHolds();
            lockStep = -1;
        }

        if (track != selectedTrack)
            moreSteps = 0; // la sélection de plusieurs pas est celle d'une piste

        selectedTrack = track;
        trackGroup = track / ui::kTracksPerGroup;
        syncFx1Page();
        slicePage = 0;
        sliceMarker = 0.0f;
        sliceSelected = 0; // éditeur ouvert : la première slice de la nouvelle piste
        slotPage = juce::jmax (0, currentSlot()) / slotPageSize();
        stepPage = playingStep() >= 0 && ! manualStepPage ? session::pageOfStep (playingStep()) : 0;
        refreshSample();
    }

    // Modes des pads dans l'ordre de leurs touches. FREEZE verrouillé compte comme un mode ; sans delay
    // dans la part, il est sauté.
    void DecaTrackEditor::cycleTrigMode (int delta)
    {
        constexpr StepMode kModes[] = { StepMode::Trig, StepMode::Chrom, StepMode::Slice, StepMode::SlotPads };
        constexpr int kFreezeIndex = 4, kCount = 5;
        int current = 0; // TRIG

        for (int i = 0; i < kFreezeIndex; ++i)
            if (stepMode == kModes[i])
                current = i;

        bool anyDelay = false;

        for (int t = 0; t < kNumTracks; ++t)
            anyDelay = anyDelay || hasDelay (t);

        if (delayControl())
            current = kFreezeIndex;

        int next = (current + delta + kCount) % kCount;

        if (next == kFreezeIndex && ! anyDelay)
            next = (next + delta + kCount) % kCount;

        if (freezeLatched)
            pressFreeze (true); // relâche

        const auto mode = next == kFreezeIndex ? StepMode::Trig : kModes[next];

        if (stepMode != mode)
            setStepMode (mode);

        if (next == kFreezeIndex)
        {
            lockStep = -1; // le Freeze du mode est en direct, sans p-lock
            pressFreeze (true);
        }
    }

    void DecaTrackEditor::toggleSolo (int track)
    {
        processor.editProject (trackLabel ("Solo", track), [&] (model::Project& p) { session::toggleTrackSolo (p, track); });
        refreshProject();
        showMessage ("T" + juce::String (track + 1) + (project.trackMix (track).solo ? " SOLO" : " SOLO OFF"));
    }

    void DecaTrackEditor::pressStepPage (bool shift)
    {
        if ((stepMode == StepMode::Slots || stepMode == StepMode::SlotPads) && ! shift)
        {
            stepSlotPage();
            return;
        }

        if (stepMode == StepMode::Slice && ! shift)
        {
            stepSlicePage();
            return;
        }

        if (shift) // Maj + PAGE : une page de plus (16, 32, 48, 64, puis 16)
        {
            const auto ref = editRef();
            const int length = session::nextPageLength (pattern().length);
            processor.editProject ("Length", [&] (model::Project& p) { session::setPatternLength (p, ref, length); });
            refreshProject();
            showMessage ("LEN " + juce::String (length));
            return;
        }

        manualStepPage = playing;
        stepPage = (stepPage + 1) % session::stepPageCount (trackLength());
    }

    void DecaTrackEditor::togglePlay (bool shouldPlay)
    {
        // STOP à l'arrêt (le double STOP de la machine) : réarme tous les one-shots.
        if (! shouldPlay && (hostTransport ? ! playing : ! processor.playRequested()))
        {
            armOneShots (true, true);
            return;
        }

        // Dans un DAW, c'est l'hôte qui lance et arrête : le séquenceur suit son transport.
        if (hostTransport)
        {
            showMessage ("Transport : DAW");
            return;
        }

        processor.setInternalPlaying (shouldPlay);
    }

    void DecaTrackEditor::pressClickKey (bool shift)
    {
        if (shift)
        {
            const int bars = (processor.countInLength() + 1) % (Metronome::kMaxCountInBars + 1);
            processor.setCountInLength (bars);
            showMessage (bars == 0 ? juce::String ("NO COUNT-IN")
                                   : "COUNT-IN " + juce::String (bars) + (bars == 1 ? " BAR" : " BARS"));
            return;
        }

        const bool enabled = ! processor.metronomeOn();
        processor.setMetronome (enabled);
        showMessage (enabled ? "METRONOME ON" : "METRONOME OFF");
    }

    void DecaTrackEditor::tapTempo()
    {
        const double now = juce::Time::getMillisecondCounterHiRes();
        const double interval = now - lastTapMs;
        lastTapMs = now;

        if (hostTempo || interval <= 200.0 || interval >= 2000.0)
            return;

        const double tempo = 60000.0 / interval;
        changeTempo (tempo, kTapMergeId);
    }

    double DecaTrackEditor::shownTempo() const
    {
        if (hostTempo)
            return bpm; // celui que le DAW impose (Sync)

        const auto ref = editRef();
        return project.tempoOf (model::patternId (ref.bank, ref.pattern));
    }

    void DecaTrackEditor::changeTempo (double newTempo, std::uint64_t mergeId)
    {
        const auto ref = editRef();
        processor.editProject ("Tempo", [&] (model::Project& p)
        {
            if (p.patternTempo)
                p.editPattern (ref.bank, ref.pattern).setTempo (newTempo);
            else
                p.setTempo (newTempo);
        }, mergeId);
        refreshProject();
        showMessage ((project.patternTempo ? "TEMPO PTN " : "TEMPO ") + juce::String (shownTempo(), 1));
    }

    void DecaTrackEditor::dragTempo (float rise, bool fine)
    {
        constexpr float kPointsPerNotch = 4.0f;
        const int notches = juce::roundToInt (rise / kPointsPerNotch);

        if (notches == 0 && shownTempo() == dragStartTempo)
            return; // un simple clic ne change rien

        // Un cran = 1 BPM, ou 0,1 avec Maj, à partir d'une valeur ronde.
        const double perBpm = fine ? 10.0 : 1.0;
        const double tempo = (std::round (dragStartTempo * perBpm) + notches) / perBpm;
        changeTempo (tempo, gestureId);
    }

    void DecaTrackEditor::undoRedo (bool redo)
    {
        auto& engine = processor.getEngine();
        const auto label = fromUtf8 (redo ? engine.redoLabel() : engine.undoLabel());
        const bool done = redo ? processor.redo() : processor.undo();

        if (done)
            showMessage ((redo ? "REDO " : "UNDO ") + label);
        else
            showMessage (redo ? utf8 ("Nothing to redo") : utf8 ("Nothing to undo"));

        refreshProject();
        refreshSample();
    }
}
