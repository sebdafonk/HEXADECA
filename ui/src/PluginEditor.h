#pragma once

#include "PanelLayout.h"
#include "PanelRenderer.h"
#include "PresetBrowser.h"

#include <decatrack/core/session/RexImport.h>
#include <decatrack/core/Constants.h>
#include <decatrack/core/control/MidiLearn.h>
#include <decatrack/core/control/StepShortcuts.h>
#include <decatrack/core/live/Looper.h>
#include <decatrack/core/live/Recorder.h>
#include <decatrack/core/mix/MixerMeters.h>
#include <decatrack/core/model/Project.h>
#include <decatrack/core/sample/SampleManager.h>
#include <decatrack/core/session/BankEditing.h>
#include <decatrack/core/session/OctaCompliance.h>
#include <decatrack/core/session/SampleAttributes.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace decatrack
{
    class DecaTrackProcessor;
    class MidiExportKey;
    namespace ui { class InspectorView; class HardwareView; class ImportOverlay; class SetExportJob; struct SampleBrowser; }
    // Éditeur à ratio fixe, à deux interfaces : la grille (ui/src/grid) et la façade matérielle (ui/src/hardware). Il garde une copie du projet
    // pour l'affichage ; toute modification passe par DecaTrackProcessor::editProject (undo, publication
    // vers l'audio sans verrou). Pattern montré (editRef) : le joué en lecture, sinon le choisi (2.8).
    // Un fichier Editor*.cpp par sujet : voir la structure dans CLAUDE.md.
    class DecaTrackEditor final : public juce::AudioProcessorEditor,
                                  public juce::FileDragAndDropTarget,
                                  private juce::Timer
    {
    public:
        explicit DecaTrackEditor (DecaTrackProcessor&);
        ~DecaTrackEditor() override;

        void resized() override;

        bool keyPressed (const juce::KeyPress&) override;
        bool keyStateChanged (bool isKeyDown) override;
        void focusLost (FocusChangeType) override;

        bool isInterestedInFileDrag (const juce::StringArray& files) override;
        void fileDragEnter (const juce::StringArray& files, int x, int y) override;
        void fileDragMove (const juce::StringArray& files, int x, int y) override;
        void fileDragExit (const juce::StringArray& files) override;
        void filesDropped (const juce::StringArray& files, int x, int y) override;


        void startSetExport (const juce::File& parent); // export du Set, sur un thread à part (aussi : captures)
        ui::HardwareView& hardware() noexcept { return *hardwareView; } // outil de vérification de l'Akai Fire

    private:
        friend class ui::InspectorView;
        friend class ui::HardwareView;

        // ---- PluginEditor.cpp, EditorPaint.cpp ----
        void timerCallback() override;
        void refreshProject();
        void refreshProjectTitle();
        void refreshSample();
        void refreshPlayheads(); // têtes de lecture du sample montré (EditorPlayhead.cpp)
        void refreshTransport();
        void updateMeters();
        ui::ScreenInfo makeScreenInfo() const;

        const model::Pattern& pattern() const;
        const model::TrackSound& sound (int track) const;
        int trackLength() const;
        int playingStep() const;  // pas joué par la piste sélectionnée, -1 à l'arrêt

        // ---- EditorInput.cpp, EditorKeys.cpp, EditorKnobs.cpp, EditorSamples.cpp ----
        int trackAt (juce::Point<float> basePos) const noexcept; // touche de piste visée, ou -1

        float knobValue (int knob) const;
        // Texte d'un encodeur A..F à une position, pour la saisie au clavier ; vide s'il ne règle rien.
        juce::String knobText (int knob, float position) const;
        void setKnobValue (int knob, float value, std::uint64_t mergeId);
        void resetKnob (int knob);

        void pressStep (int key, bool shift);
        void pressTrack (int track, bool shift);
        void pressStepPage (bool shift);
        enum class StepMode { Trig, Chrom, Slice, Slots, Chain, Scene, Record, SlotPads, PickPattern, PickBank, Velocities, Retrigs };
        void selectLockStep (int key, bool shift, bool add = false); // clic droit sur un pas : p-locks (EditorKnobs.cpp)

        // Les pas sélectionnés de la piste (bit = pas), celui de lockStep compris ; 0 : aucun. Ctrl +
        // clic droit en ajoute : p-locks, verrous de sample et de slice vont à tous.
        std::uint64_t selectedSteps() const noexcept
        {
            return lockStep < 0 ? 0u : (std::uint64_t { 1 } << lockStep) | moreSteps;
        }

        template <typename Edit>
        static void forEachStep (std::uint64_t steps, Edit&& edit)
        {
            for (int step = 0; step < 64; ++step)
                if ((steps >> step & 1u) != 0)
                    edit (step);
        }
        void clearLockStep();
        void validateLockStep();                  // désélectionne un pas sorti de la piste
        std::optional<model::ParamId> knobParam (int knob) const;
        std::optional<model::ParamId> extraParam (int page) const; // septième réglage d'une page : SEND ou HCUT
        bool setSetupKnob (int knob, float position, std::uint64_t mergeId); // page SETUP : slices, BPM ; false si l'encodeur n'en règle pas
        void nudgeCondition (int delta, bool shift);   // flèches haut / bas (EditorTrigs.cpp)
        void nudgeMicroTiming (int delta, bool shift); // flèches gauche / droite
        void toggleSlide();                            // SLIDE : tous les pas choisis
        // ---- EditorOneShots.cpp : trigless trig et one-shots (module 2d) ----
        void toggleTrigless (bool shift);              // TLESS : tous les pas choisis ; Maj : trigless lock
        void toggleOneShot();                          // 1SHOT : trig de lecture, ou d'enregistrement
        void armOneShots (bool arm, bool allTracks);   // réarme ou désarme (piste choisie ou toutes)
        void showOneShotMenu (juce::Rectangle<float> screenBounds); // clic droit sur STOP
        void refreshOneShots();                        // pistes désarmées, du moteur
        void pressFill (bool shift);                   // touche FILL enfoncée
        void releaseFill();                           // touche FILL relâchée
        bool fillActive() const;
        // ---- EditorFreeze.cpp : freeze du delay (« delay control ») ----
        void pressFreeze (bool shift);   // touche FREEZE ou M : pas sélectionné, scène, ou en direct
        void releaseFreeze();
        bool delayControl() const { return freezeHeld || freezeLatched; } // pas : longueurs de boucle
        void pressFreezeStep (int key);
        void pressFreezeTrack (int track);
        void publishFreeze();           // pistes gelées et longueur -> moteur
        void restoreFreeze();           // fenêtre rouverte
        bool hasDelay (int track) const;
        bool freezeShown() const;       // LED de la touche FREEZE
        void freezeKeyLook (int key, ui::KeyLook& look, juce::String& label) const;
        juce::String freezePrompt() const;
        bool handleTrigKey (const juce::KeyPress& key); // flèches, W et M ; true si la touche est prise
        void togglePlay (bool shouldPlay);
        void pressClickKey (bool shift);          // métronome ; Maj : longueur du pré-compte
        void tapTempo();
        void dragTempo (float rise, bool fine); // Maj + encodeur LEVEL
        double shownTempo() const;              // du DAW (Sync), sinon du projet ou du pattern montré
        void changeTempo (double bpm, std::uint64_t mergeId);
        void undoRedo (bool redo);

        // ---- EditorPlay.cpp (modes CHROM et SLICE) ----
        bool inPlayMode() const
        {
            return stepMode == StepMode::Chrom || stepMode == StepMode::Slice || stepMode == StepMode::SlotPads
                   || stepMode == StepMode::Velocities || stepMode == StepMode::Retrigs;
        }
        void pressPlayKey (int key);
        void pressTrigPad (int track, bool quiet = false);        // joue la piste tant que le pad est tenu (quiet : sans message)
        int firstShownTrack() const noexcept { return trackGroup * ui::kTracksPerGroup; } // grille et mixer
        void trigPadLook (int track, ui::KeyLook& look) const;
        void lockPadOnSteps (StepMode mode, int value); // CHROM, SLICE, SLOT, VELOCITIES, RETRIGS : p-lock du pas sélectionné

        // ---- EditorTrigModes.cpp (façade : menu TRIG MODE, P + 1..4) ----
        static constexpr int kNumTrigModes = 5;
        int trigMode() const; // 0 TRACKS .. 4 SLOT ; -1 : un autre mode (CHROM, REC TRIGS, FREEZE...)
        void applyTrigMode (int mode);
        void leaveFreeze();
        bool handlePartKey (const juce::KeyPress& key);

        // ---- EditorKeyboard.cpp (clavier MIDI) ----
        void publishKeyboard();     // piste, pads affichés et slot du pas, vers le moteur
        void takeKeyboardNotes();   // notes jouées : verrou du pas sélectionné, message
        void showKeyboardMenu (juce::Rectangle<float> boxBounds);
        void releasePlayedKey();                  // touche relâchée : fin de la note

        // ---- EditorNoteRecord.cpp (notes MIDI enregistrées sur les pas) ----
        void toggleNoteRecord();                   // en jouant : Maj + R, touche ronde de la grille
        void toggleGridRecord();                   // touche ronde : les pads (grille : les cases) posent des pas
        // Les pads jouent (pistes ou mode) au lieu de poser des pas. Sous REC, un pas sélectionné en CHROM,
        // SLICE ou SLOT les fait aussi jouer : le pad le verrouille.
        bool padsPlay() const
        {
            return ! gridRecord || sliceEditor || stepMode == StepMode::Slots || (lockStep >= 0 && inPlayMode() && ! holdingLock);
        }
        // REC : Grid rec ou enregistrement en jouant. Éteint, rien ne crée ni ne verrouille de pas.
        bool recOn() const noexcept { return noteRecord || gridRecord; }
        // Les pads et les lettres jouent au lieu de poser des pas.
        bool playsPads() const { return padsPlay(); }
        void showRecOff();                         // « REC OFF » : le geste demandait REC
        // Les pas qu'un verrou peut écrire : tous sous REC, sinon ceux qui ont déjà un trig.
        std::uint64_t lockableSteps (std::uint64_t steps) const;

        // ---- EditorHold.cpp : lettres tenues ; avec Maj, les encodeurs verrouillent leur pas ----
        void pressLetter (int key, bool shift);
        void releaseLetter (int key);
        bool lettersHoldSteps() const;             // une lettre tenue désigne un pas
        void holdLetter (int key, int step, bool removeOnRelease, bool togglesRec);
        // Encodeur : Maj affine, sauf quand il verrouille un pas tenu (Maj fait alors partie du geste).
        bool fineDrag (const juce::ModifierKeys& mods) const noexcept { return mods.isShiftDown() && ! holdingLock; }
        void syncHeldLock();                       // Maj + lettre : le pas sélectionné tant qu'elle est tenue
        void endHeldLock();
        void cancelStepHolds();                    // focus perdu, autre piste
        void beginKnobGesture();                   // avant de lire la valeur d'un encodeur qu'on saisit
        void deselectSteps();
        bool handleRecordKey (const juce::KeyPress& key); // Maj + R, façade : C V B N ; true si la touche est prise
        bool handlePanelRecKey (const juce::KeyPress& key);
        void releasePanelRecKeys (bool all);   // C : façade seulement ; V B N : les deux interfaces
        // ---- EditorRecShortcuts.cpp : notes MIDI pour REC1..3 ----
        void showRecNoteMenu (int key, juce::Rectangle<float> screenBounds); // clic droit sur REC1..3
        juce::String recNotePrompt() const;        // pendant l'apprentissage d'une note, sinon vide
        void refreshRecShortcuts();                // piste choisie publiée, note apprise
        void takeRecordedNotes();                  // écrit les notes rendues par le moteur
        juce::String noteRecordPrompt() const;     // ligne d'état tant que REC est armé
        void showNoteRecordMenu (juce::Rectangle<float> boxBounds); // clic droit : quantification
        void shiftOctave (int delta);             // CHROM : flèches haut / bas
        void stepSlicePage();                     // SLICE : touche PAGE
        void cycleOctave();                       // CHROM : touche PAGE de la façade
        int slicePageShown() const;
        // Pads de jeu montrés à la fois : 16, comme les pas.
        int padPageSize() const noexcept { return ui::kNumSteps; }
        int slotPageSize() const noexcept { return stepMode == StepMode::SlotPads ? padPageSize() : ui::kNumSteps; } // liste : 16
        void playKeyLook (int key, ui::KeyLook& look, juce::String& label) const;

        // ---- EditorSlots.cpp (mode SLOTS : les 128 slots Flex ou Static) ----
        bool currentListStreamed() const;         // piste Static : liste Static, sinon Flex
        int currentSlot() const;                  // slot du pas sélectionné, sinon de la part (-1 : aucun)
        void pressSlotStep (int key);             // choisit le slot (ou le verrouille sur le pas) et le joue
        void stepSlotPage (int delta = 1);        // PAGE : 16 slots de plus (ou de moins)
        void pressSlotPad (int key);              // mode SLOT : le pad joue un slot de la machine
        void slotPadLook (int key, ui::KeyLook& look, juce::String& label) const;
        void loadSlots (const juce::StringArray& files, int firstSlot, bool streamed);
        void chooseSlotFile();                    // LOAD en mode SLOTS : le navigateur
        void chooseSlotFileDialog();              // le sélecteur du système
        void clearCurrentSlot();                  // Suppr en mode SLOTS
        void fillSlotScreen (ui::ScreenInfo& info) const;

        // ---- EditorSlices.cpp (éditeur de slices, touche SLICE du haut) ----
        bool sliceTarget (model::MachineType& machine, int& slot) const; // le sample édité ; false : aucun
        void toggleSliceEditor();
        void selectSlice (int index);
        void moveSliceMarker (float position);
        void editSlices (const std::function<void (model::SampleSetup&)>& change, std::uint64_t mergeId);
        float sliceKnobValue (int knob) const;    // knob : 0 (A) .. 5 (F)
        void setSliceKnob (int knob, float value, std::uint64_t mergeId);
        void showSliceMenu();
        void applySliceMenu (int item);
        void fillSliceScreen (ui::ScreenInfo& info) const;
        // EditorSliceZoom.cpp : zoom (anchor : position du sample gardée à l'écran), la vue suit le repère.
        void setSliceZoom (float zoom, float anchor);
        void followSliceMarker();
        float sliceViewToSample (float screenFraction) const;
        void fillSliceZoom (ui::ScreenInfo& info) const;

        // ---- Éditeur de sample : menus TRIM, SLICE, EDIT, ATTR, FILE (EditorSample*.cpp) ----
        enum class SamplePage { Trim, Slice, Edit, Attr, File };
        enum class KnobRole { None, Mark, Start, End, Loop, Select, Zoom, Level, Row, From, To };

        struct MenuRow
        {
            juce::String label, value;
            int id = 0;
            bool enabled = true;
            bool marked = false; // ATTR : le réglage prioritaire (flèche)
        };

        static KnobRole knobRole (SamplePage page, int knob) noexcept; // encodeur A..F (0..5) de la page
        std::vector<MenuRow> sampleMenu() const;     // lignes de la page, ou de la sous-liste en cours
        void setSamplePage (SamplePage page);
        void pressSampleRow (int row);               // choisit la ligne ; l'exécute sauf en ATTR
        void stepSampleValue (int steps, bool fine); // ATTR : change la valeur de la ligne choisie
        double sampleSeconds() const;                // durée du sample édité, 0 : inconnue
        // EditorSampleAttr.cpp
        juce::String attrText (int row, const model::SampleSetup& setup) const;
        float attrKnob (int row, const model::SampleSetup& setup) const;
        void attrSetKnob (int row, float position, model::SampleSetup& setup);
        void attrStep (int row, int steps, bool fine, model::SampleSetup& setup);
        // EditorSampleEdit.cpp : page EDIT et page FILE
        void applyEdit (int id);
        void applyFile (int id);
        bool writeEdited (const render::MultiChannelBuffer& audio, double rate, const std::string& source, const char* suffix,
                          std::string& written);

        // ---- EditorBanks.cpp (module 2.8) ----
        session::PatternRef editRef() const;       // pattern montré et édité
        void updateShownPattern();
        void setStepMode (StepMode mode);         // choisir le mode actif revient à Trig
        void pressChainStep (int key);            // ajoute un pattern de la bank montrée à la chaîne
        void stopChain();                         // plus de chaîne, le pattern courant reste
        void chainKeyLook (int key, ui::KeyLook& look) const;
        void cancelBankMode();                    // Échap : retour à TRIG, chaîne en saisie abandonnée
        bool chaining() const;                    // saisie d'une chaîne en cours
        // Façade, touches PTN et BANK : les pads choisissent le pattern (1..16) ou la bank (A..P).
        bool picking() const noexcept { return stepMode == StepMode::PickPattern || stepMode == StepMode::PickBank; }
        void pressPickKey (int key);
        void pickKeyLook (int key, ui::KeyLook& look, juce::String& label) const;
        void choosePattern (int id);              // joué à la fin du pattern en cours
        void applyChainDraft();
        bool removeLastChainEntry();              // touche NO pendant la saisie ; false hors saisie
        juce::String modePrompt() const;
        void editClipboard (int action, bool onPart = false);          // Maj + transport : 0 copier, 1 effacer, 2 coller
        void cycleTrigMode (int delta);           // Maj + flèches : TRACKS, TRIG, CHROM, SLICE, SLOT, FREEZE
        void toggleSolo (int track);              // Ctrl+F1..F12
        void editStepClipboard (int action);      // idem sur le pas sélectionné (et Ctrl+C, Ctrl+V)
        void transportClipboard (int action);     // scène, pas sélectionné ou pattern, selon le mode

        // ---- EditorInterface.cpp : les deux interfaces et les menus qu'elles partagent ----
        void setHardwarePanel (bool hardware);
        void setTrackLevel (int track, float knob, std::uint64_t mergeId);
        void showConditionMenu (juce::Rectangle<float> screenBounds); // condition du pas sélectionné
        void toggleCue (int track);
        void showPatternMenu (juce::Rectangle<float> screenBounds);
        void showPartMenu (juce::Rectangle<float> screenBounds);
        void choosePart (int part);
        void showFxTypeMenu (int slot, juce::Rectangle<float> screenBounds);

        // ---- EditorSkin.cpp ----
        void showSkinMenu (juce::Rectangle<float> screenBounds);
        void applySkin (juce::Colour); // couleur d'accent, réglage de la machine
        void toggleLightMetal();       // aluminium clair ou sombre, réglage de la machine
        void repaintSkin();

        // ---- EditorProject.cpp (module 2.12) ----
        void showProjectMenu (juce::Rectangle<float> screenBounds);
        void confirmDiscard (std::function<void()> then); // demande si des modifications seraient perdues
        void newProject (bool withDemoKit);
        void chooseProjectToOpen();
        void openProjectFile (const juce::File& file);
        void saveProject (bool chooseFile);
        void saveProjectFile (const juce::File& file);
        void chooseSampleFolder();
        void chooseExportFolder();                       // menu du projet > Export...
        void exportProjectTo (const juce::File& parent); // projet et samples utilisés, sur un thread à part

        // ---- EditorImport.cpp (import d'un Set externe) ----
        void chooseSetToImport();

        // ---- EditorSampleFolders.cpp (clic droit sur le nom du projet) ----
        void showSampleFolderMenu (juce::Rectangle<float> screenBounds);
        void chooseSearchFolder();
        void openManual();                                                     // manuel PDF (EditorManual.cpp)
        void openDonatePage();                                                 // ko-fi.com/dafonk
        void setTempoMode (bool perPattern);
        void setTempoSync (bool sync);
        // shown : page concernée (l'inspecteur de la grille en montre plusieurs) ; -1 : celle des encodeurs.
        int lockedStep (int shown = -1) const; // pas que les encodeurs verrouillent ; -1 sur une page de réglage
        bool sceneEdit (int shown = -1) const; // les encodeurs écrivent dans la scène éditée
        void fillPageParams (ui::ScreenInfo&, int shown) const; // noms et valeurs des 6 encodeurs
        void toggleMasterTrack();
        void searchSampleFolders();

        // ---- EditorImport.cpp (suite) ----
        // ---- EditorScale.cpp (gamme de la piste : pads CHROM et clavier MIDI) ----
        int trackScale() const; // SCAL de la piste choisie, 0 : sans
        int trackRoot() const;  // ROOT, 0 (C) .. 11
        int chromSemitones (int key) const; // demi-tons du pad CHROM key, octave comprise
        juce::String scaleName() const;     // "C MAJ", vide sans gamme
        void showScaleMenu (juce::Rectangle<float> boxBounds); // clic droit sur CHROM

        // known : où les samples ont été trouvés lors d'un import précédent (Open recent).
        void importSet (const juce::File& projectFolder, const juce::File& audioFolder,
                        std::vector<std::pair<std::string, std::filesystem::path>> known = {});
        void showImportReport (const juce::String& title, const juce::String& report);
        void projectReplaced (const juce::String& text);
        void warnMissingSamples();
        bool handleProjectKey (const juce::KeyPress& key); // Ctrl+S, O, N (standalone)
        void pressSavePart();
        void pressReloadPart();

        // ---- EditorScenes.cpp (module 2.7) ----
        bool inSceneMode() const { return stepMode == StepMode::Scene; }
        int editedScene() const;                  // scène posée sur le côté sceneSide
        float paramValue (model::ParamId id, int shown = -1) const; // du pas sélectionné, de la scène, ou de la part
        bool paramLocked (model::ParamId id, int shown = -1) const; // verrouillée sur ce pas ou dans cette scène
        void pressSideKey (int side, bool shift);  // touches A et B ; FUNC : coupe le côté
        void pressSceneStep (int key);
        void setSceneKnob (model::ParamId id, float value, std::uint64_t mergeId);
        void resetSceneKnob (model::ParamId id);
        void clearSceneTrackLocks();              // Suppr : les locks de la piste dans la scène
        void editSceneClipboard (int action);     // Maj + transport : 0 copier, 1 effacer, 2 coller
        void sceneStepLook (int key, ui::KeyLook& look) const;
        void sideKeyLook (int side, ui::KeyLook& look) const;
        juce::String scenePrompt() const;
        void dragCrossfader (const ui::Control& fader, float baseX);
        void refreshCrossfader();                 // automation : le curseur suit

        // ---- EditorOcta.cpp (mode « Octatrack behaviour ») ----
        void toggleOctaMode();                     // case du menu du projet ; montre les pistes non conformes
        bool refuseMachine (int track, model::MachineType machine); // true : refusée, message montré
        bool refuseContent (int blocked, const juce::String& what); // collage, RELOAD, kit : blocked >= 0
        void chooseMachine (model::MachineType machine);
        void goToViolation (const session::OctaViolation& violation);

        // ---- EditorSetExport.cpp (export du Set, mode « Octatrack behaviour ») ----
        void chooseSetExportFolder();
        void closeSetExport();                          // en cours : abandonné

        // ---- EditorMachines.cpp (module 2.10) ----
        int shownPage() const;                    // page dont les encodeurs agissent (selon la machine)
        void setMachineKnob (float position, std::uint64_t mergeId);
        void freezePickup(); // double-clic sur la boucle d'un Pickup : WAV, slot Flex, éditeur de sample
        void toggleMonitor(); // Pickup : écoute de l'entrée pendant l'enregistrement, OFF <-> AUTO (EditorMachines.cpp)
        void pressLooperKey (live::LooperCommand command); // REC1..3
        void refreshLooper();
        double sampleRateShown() const;
        void looperKeyLook (int key, ui::KeyLook& look) const;
        void fillMachineScreen (ui::ScreenInfo& info) const;
        void refreshTracks();                     // indicateurs des pistes : qui sonne, loopers

        // ---- EditorRecorders.cpp (module 2.9) ----
        void pressRecKey (live::LooperCommand command, bool shift); // REC1..3 ; Maj + REC1 / 2 : réglages et trigs
        void releaseRecKey();                                       // REC1 relâché (TRIG = HOLD)
        void toggleRecordStep (int step);          // trig d'enregistrement de la piste choisie
        void showRecordPage (bool shown);
        int fx1Page() const;   // page d'encodeurs que montre FX1 : filtre, EQ ou effet du slot 1
        void syncFx1Page();    // la page active suit ce que montre FX1
        void refreshRecorder();
        void fillRecorderScreen (ui::ScreenInfo& info) const;

        // ---- EditorShortcuts.cpp (AZERTY : les 16 pas au clavier) ----
        bool handleStepShortcut (const juce::KeyPress&);
        void releaseStepKey (int step);           // fin de la note tenue au clavier

        // ---- EditorMidi.cpp (MIDI learn) ----
        void showMidiMenu (const ui::Control&);   // clic droit sur un encodeur ou le crossfader
        void refreshMidi();                       // valeurs reçues pour les encodeurs
        juce::String midiPrompt() const;          // pendant l'apprentissage, sinon vide
        bool cancelMidiLearn();                   // false : aucun apprentissage en cours

        // ---- EditorLfo.cpp (module 2.5) ----
        void fillLfoScreen (ui::ScreenInfo& info, int shown) const; // forme du LFO de la page, marches de DESIGN
        void editDesignAt (juce::Point<float> basePos, juce::Rectangle<float> area); // clic ou glisser sur les marches
        void setArpOffset (int step, int semitones);   // machine MIDI, ARP SETUP (EditorMidiMachine.cpp)
        void toggleArpStep (int step);
        void fillMidiScreen (ui::ScreenInfo& info) const;

        void openFileChooser();   // le sélecteur de fichiers du système

        // ---- EditorBrowser.cpp (navigateur de samples, avec pré-écoute) ----
        void openBrowser (int slot = -1, bool streamed = false); // slot >= 0 : charge ce slot
        void closeBrowser();
        void browseTo (const juce::File& folder);
        void browserSelect (int index);        // un fichier choisi est joué (AUTO)
        void browserScroll (bool places, int rows);
        void browserActivate();                // dossier : y entrer ; fichier : le charger
        void browserParent();
        void browserLoad();
        void browserPlay();
        void browserAddFolder();               // le dossier montré rejoint les dossiers de samples
        void browserSystemDialog();
        void setPreviewLevel (float db);
        void togglePreviewCue();
        void togglePreviewAuto();
        bool handleBrowserKey (const juce::KeyPress& key); // flèches, Entrée, Échap
        void refreshBrowser();
        void loadFiles (const juce::StringArray& files, int firstTrack);

        // ---- EditorPreset*.cpp (presets et kits, façade ; bibliothèque : session::PresetLibrary) ----
        session::PresetLibrary presetLibrary();
        void openPresets (session::LibraryKind kind, ui::PresetBrowser::Mode mode);
        void closePresets();
        void refreshPresets();                 // relit la liste (tri, filtre, recherche)
        void syncPoolRows();
        void presetHighlight (int index);
        void presetScroll (int rows);
        void presetSetBank (int bank);
        std::optional<model::Preset> rowPreset (int slot);
        void loadPreset (const model::Preset& preset);
        void loadKit (const model::Kit& kit);
        void presetActivate();                 // Entrée, YES : charger, enregistrer ici, cocher
        void presetBack();                     // Échap, NO
        void presetConfirm (const juce::String& question, std::function<void()> then);
        void presetSaveDialog (int slot);
        void presetNameEntered();
        void reportLibrary (session::LibraryStatus status, const juce::String& done);
        std::optional<model::Project> previewProject (bool withSound);
        void preloadPreview();                 // les samples de la ligne choisie, avant le premier pad
        void endPreview();
        void pressPresetPad (int pad, bool shift);
        juce::String presetPrompt() const;     // ligne d'état sous l'écran
        std::vector<ui::PresetEntry> presetEntries() const; // lignes du panneau ouvert
        void openPresetPanel (ui::PresetBrowser::Panel panel);
        std::vector<int> presetTargets() const;
        void pressPresetEntry (int index);
        void addSelectionToPool (const std::vector<int>& slots);
        void saveToPool (int index);
        void renamePreset (int slot, const std::string& name);
        void deletePresets (const std::vector<int>& slots);
        void applyPresetTags();
        void presetToggleTag (int tag);
        bool handlePresetKey (const juce::KeyPress& key);

        // ---- EditorRex.cpp (boucles REX2) ----
        struct RexOffer
        {
            int track = 0;
            session::RexPlacement placement {};
            int slices = 0, droppedSlices = 0;
            double bpm = 0.0;
        };
        void offerRexTrigs (session::PatternRef ref, std::vector<RexOffer> offers); // « Place trigs » ?
        void showMessage (const juce::String& text);

        DecaTrackProcessor& processor;
        float scale = 1.0f;

        // Interaction.
        float dragStartValue = 0.0f;
        float dragStartY = 0.0f;
        std::uint64_t gestureId = 0;     // un geste d'encodeur = une étape d'undo
        double dragStartTempo = 0.0;
        std::uint64_t nextGestureId = 1000;
        struct MidiGesture { std::uint64_t mergeId = 0, context = 0; std::uint32_t time = 0; };
        std::array<MidiGesture, control::kNumKnobTargets> midiGestures {}; // de même, par les CC
        int dropTrack = -1;              // piste visée pendant un glisser de fichiers
        double lastTapMs = 0.0;
        std::unique_ptr<juce::FileChooser> chooser;
        std::unique_ptr<MidiExportKey> midiExport; // EditorMidi.cpp
        void addMidiExportKey();
        std::unique_ptr<ui::SampleBrowser> browser; // avant les deux interfaces, qui le lisent
        std::unique_ptr<ui::PresetBrowser> presets = std::make_unique<ui::PresetBrowser>();
        std::unique_ptr<ui::HardwareView> hardwareView;
        bool hardwarePanel = false;      // façade à pads ; sinon la vue grille, son séquenceur (réglage de la machine)
        std::unique_ptr<ui::ImportOverlay> importOverlay; // barre de progression, pendant un import
        std::unique_ptr<ui::SetExportJob> setExport;      // export du Set : en cours, ou rapport affiché

        // Copie du projet pour l'affichage.
        model::Project project;
        std::uint64_t projectRevision = 0;
        bool projectLoaded = false;
        juce::String projectTitle;

        // Navigation.
        int selectedTrack = 0;
        int trackGroup = 0; // lot de 8 pistes montré par la grille et le mixer ; suit la piste choisie
        int page = 0;                    // page de paramètres (SRC..FX2, ou page FUNC : SETUP, FILTER, EQ)
        int stepPage = 0;                // page de pas affichée
        bool manualStepPage = false;     // PAGE pressée pendant la lecture : la page ne suit plus le pas joué
        int lockStep = -1;               // pas de la piste sélectionné pour les p-locks (clic droit), -1 : aucun
        std::uint64_t moreSteps = 0;     // les autres pas sélectionnés avec lui (Ctrl + clic droit)
        bool fillLatched = false;        // mode Fill verrouillé (Maj + FILL, touche W)
        bool freezeHeld = false;         // touche FREEZE ou M tenue
        bool freezeLatched = false;      // mode verrouillé (Maj + FREEZE)
        bool freezeKeyDown = false;      // touche M enfoncée (répétition ignorée)
        std::uint32_t freezeTracks = 0;  // pistes gelées par la touche
        std::uint32_t spentOneShots = 0, spentRecordOneShots = 0; // pistes aux one-shots désarmés
        int freezeTime = 0;              // longueur de boucle en 1/64 de noire, 0 : TIME du delay
        int freezeRate = 0;              // façade : boucle de 1/n de ronde (pads FREEZE), 0 : TIME du delay
        StepMode stepMode = StepMode::Trig; // rôle des touches de pas

        bool gridRecord = false;         // façade : REC allumé, les pads sont des pas
        // Enregistrement des notes : la piste choisie, tant qu'armé.
        bool noteRecord = false;
        bool noteRecordKeyDown = false;  // Maj + R enfoncé (répétition ignorée)
        static constexpr int kNumPanelRecKeys = 4;
        static constexpr char kPanelRecKeys[kNumPanelRecKeys] = { 'C', 'V', 'B', 'N' }; // façade : touche ronde, REC1..3
        unsigned panelRecKeysDown = 0;
        bool noteRecordQuantize = true;  // réglage de la machine : au pas, sinon au micro-pas
        std::uint64_t noteRecordMerge = std::uint64_t { 1 } << 40; // une prise = une étape d'undo

        // Jeu en direct.
        control::HeldStepKeys heldKeys;  // touches de pas tenues au clavier
        control::StepHolds stepHolds;    // et les pas qu'elles désignent sous REC
        bool holdingLock = false;        // la sélection vient d'une lettre tenue avec Maj
        int heldFromStep = -1;           // sélection à rendre au relâchement
        std::uint64_t heldFromMore = 0;
        int holdTrack = 0, holdPattern = 0; // où les lettres ont été pressées
        std::uint64_t heldGesture = 0, endedGesture = 0; // geste d'encodeur qui verrouillait un pas tenu
        int playedKey = -1;              // touche de pas qui tient une note, -1 : aucune
        int playedTrack = 0;             // et sa piste
        int octave = 0;                  // CHROM : décalage en octaves des 32 pads
        int slicePage = 0;               // SLICE : page de slices (16 sur la façade, 32 sur la grille)
        int slotPage = 0;                // SLOTS : pages de 16 slots (liste) ou de 32 (pads SLOT)

        // Éditeur de slices (les touches de pas sont alors en mode SLICE).
        bool sliceEditor = false;
        float sliceMarker = 0.0f;        // repère, fraction du sample
        int sliceSelected = -1;          // slice choisie, -1 : aucune
        float sliceZoom = 1.0f, sliceView = 0.0f;            // vue : [sliceView, sliceView + 1 / sliceZoom)
        SamplePage samplePage = SamplePage::Slice;
        int sampleRow = 0, sampleScroll = 0;                 // ligne choisie et première ligne montrée du menu
        int sampleSub = 0, gridCount = 0;                    // sous-liste : 1 nombre de slices, 2 calage sur les zéros
        float editFrom = 0.0f, editTo = 1.0f;               // sélection de la page EDIT
        int viewChannel = -1;                                // CHANGE VIEW : -1 les deux, 0 gauche, 1 droite
        session::TempoPriority tempoPriority = session::TempoPriority::Tempo;
        mutable std::vector<float> zoomOverview;             // crêtes de la vue zoomée (clé : zoomKey)
        mutable juce::String zoomKey;

        // Banks et patterns (module 2.8).
        int focusTicks = 0; // standalone : clavier donné à l'éditeur dès l'ouverture
        int shownPattern = 0;            // identifiant global du pattern montré (voir editRef)
        int playingPattern = 0;          // pattern que le séquenceur joue (copie du processor)
        int chainEntry = 0;
        bool changePending = false;
        int viewedBank = 0;              // bank montrée par les touches de pas en mode PTN / ARR
        std::vector<int> chainDraft;     // chaîne en saisie (identifiants globaux)
        session::Clipboard clipboard;
        int blinkTicks = 0;              // clignotement du pattern en attente

        // Sample de la piste sélectionnée.
        sample::SlotStatus slotStatus;
        std::vector<std::pair<float, bool>> playheads; // position 0..1, vers l'arrière
        int shownSlot = -2;
        std::uint64_t shownSamplesVersion = 0;

        live::LooperStatus looperStatus;  // looper de la piste choisie (module 2.10)
        std::vector<float> looperWave;    // crêtes de sa boucle ou de l'enregistrement en cours
        std::array<ui::TrackState, kNumTracks> trackStates {};
        live::RecorderStatus recorderStatus; // recorder de la piste choisie (module 2.9)
        int pageBeforeRecord = 0;            // page à retrouver en quittant le mode Record

        // Transport (copie de l'état du processor).
        bool playing = false;
        bool hostTransport = false; // le DAW lance et arrête
        bool hostTempo = false;     // le DAW impose aussi son tempo (Sync)
        double bpm = 120.0;
        std::int64_t tick = -1;
        std::array<std::int64_t, kNumTracks> trackTicks {}; // pas de chaque piste (vitesse propre)

        // Vu-mètres : crête affichée (0..1 de la hauteur) et maintien du voyant de dépassement.
        std::array<float, mix::MixerMeters::kNumMeters> meterLevels {};
        std::array<int, mix::MixerMeters::kNumMeters> clipHold {};

        std::array<bool, kNumTracks> busActive {};
        int pollCounter = 0;

        // Scènes (module 2.7).
        int sceneSide = 0;               // côté édité en mode scène : 0 = A, 1 = B
        float shownCrossfader = 0.0f;    // position affichée (copie du paramètre du processor)
        juce::String message;
        int messageTicks = 0;
        int countInShown = 0; // mesures restantes du pré-compte

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DecaTrackEditor)
    };

    // Fichier décodé (TRES, zoom), le dernier gardé en mémoire ; nullptr : illisible (EditorKnobs.cpp).
    const render::MultiChannelBuffer* decodedSampleFile (const std::string& path, double& sampleRate);
}
