#pragma once

#include "../FireDevice.h"
#include "../SlDevice.h"
#include <map>
#include "PanelAssets.h"
#include "PanelRenderer.h"
#include "PresetBrowser.h"
#include "grid/InspectorView.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <optional>
#include <vector>

namespace decatrack
{
    class DecaTrackEditor;
}

namespace decatrack::ui
{
    // Seconde interface « façade matérielle » (docs/etudes/ihm-ecran.md) : un écran central, les six
    // encodeurs dessous, le crossfader, le transport et les pads (docs/decisions/E6-facade-v2.md). Comme la grille,
    // elle reprend l'état de l'éditeur et ses gestes : rien n'est tenu en double, on passe de l'une à
    // l'autre à chaud. Positions : HardwareGeometry.h ; zones : HardwareView.cpp ; souris :
    // HardwareInput.cpp et HardwareGestures.cpp ; dessin : HardwarePaint.cpp, HardwarePads.cpp et
    // HardwareScreen.cpp.
    class HardwareView final : public juce::Component
    {
    public:
        explicit HardwareView (DecaTrackEditor&);
        ~HardwareView() override;

        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

        int trackAt (juce::Point<float> basePos) const; // piste visée (fichiers déposés), ou -1
        static juce::Rectangle<float> midiKeyBounds() noexcept;

        // HardwareFire.cpp : l'Akai Fire (version autonome). fireMessage, fireFrame, fireScreen et fireLabel
        // servent aussi à l'outil de vérification, sans appareil.
        void setFire (bool on, bool remember);
        bool fireEnabled() const noexcept { return fireOn; }
        void showFireHelp();                               // AKAI FIRE HELP : le schéma des commandes (HardwareFireHelp.cpp)
        void fireTick();                                   // à chaque tick de l'éditeur
        void fireMessage (const juce::MidiMessage&);       // un pad, un bouton ou un encodeur
        fire::Frame fireFrame() const;                     // les 64 couleurs
        fire::Lamps fireLamps() const; // les voyants de ses boutons
        fire::Screen fireScreen() const;                   // l'écran OLED
        juce::String fireLabel (int pad) const;            // ce que fait un pad, pour les images de la documentation

        // HardwareSl.cpp : le Novation SL MkIII (version autonome). slMessage, slFrame et slScreens servent aussi à
        // l'outil de vérification, sans appareil.
        void setSl (bool on, bool remember);
        bool slEnabled() const noexcept { return slOn; }
        void showSlHelp();                                 // SL MK3 HELP (HardwareSlHelp.cpp)
        void slTick();                                     // à chaque tick de l'éditeur
        void slMessage (const juce::MidiMessage&);         // un pad, un bouton, un potard ou un curseur
        sl::Frame slFrame() const;                         // ses diodes
        sl::Screens slScreens() const;                     // ses cinq écrans
        static juce::String slSoftLabel (int n);           // les seize touches, pour le schéma
        juce::String slPadLabel (int pad) const;
        int slotCellAt (juce::Point<float> basePos) const; // liste des slots ouverte : case visée, ou -1
        // HardwareOcta.cpp (mode « Octatrack behaviour ») : la liste des pistes non conformes, s'il y en a,
        // et le choix de la machine.
        void showOctaListIfNeeded();
        void showMachinePanel();
        void showSetExport(); // HardwareExport.cpp : export du Set, sur l'écran
        void syncDeck(); // montre ou cache le grand écran (mixer, slots, éditeur de sample)

        void syncPresets(); // HardwarePresetInput.cpp : saisie du nom et de la recherche

        // HardwareMenu.cpp : menus TRIG MODE et PART.
        bool handleMenuKey (const juce::KeyPress& key); // Maj + haut / bas, P, Entrée, Échap ; true : touche prise
        bool pollMenu();                                // touches relâchées : applique ; true : à redessiner

    private:
        enum class Zone
        {
            None, Project, Tempo, Pattern, Undo, Redo, Skin, Chain, Mix, Save, Reload, Part, Master, Donate,
            Page, Knob, Level, KeyPtn, KeyBank, SceneA, SceneB, Fader,
            Copy, Play, Stop, Tap, Click, Fill, Freeze, KeyMode, KeyChrom, Rec, StepPage,
            Pad,                                                // rangées du bas
            SubPage, Strip, Cell, Graph, CondPrev, CondNext, MicroEarly, MicroLate, Slide, Trigless, OneShot, Clear, // écran
            CondList, SceneClear, ScreenSlots, ScreenLoad, ScreenEdit, ScreenMonitor,
            OctaBadge, OctaRow, OctaGoTo, OctaDone, OctaBack, MachineBox, // mode Octatrack
            ExportOpen, ExportDone, ExportBack,                  // export du Set
            LevelKnob, MuteKey, SoloKey,                         // mixer
            SeqGroup, SeqRuler, SeqTrack, SeqName, SeqMute, SeqSolo, SeqLevel, SeqStep, // séquenceur (vue grille)
            PresetKit,                                          // touche PRESET / KIT
            PresetBank, PresetRow, PresetItem, PresetChip, PresetOk, PresetCancel, PresetFooter, PresetBackground
        };

        struct Hit
        {
            Zone zone = Zone::None;
            int index = 0;
        };

        enum class Menu { None, TrigMode, Part, PresetKit };

        enum class Drag { None, Paint, Knob, Master, Tempo, Fader, Design, Level, ArpStep };

        // Ce que font les pads du bas, selon le mode de l'éditeur. Steps : REC allumé ; Tracks : un pad par
        // piste ; Play : les touches CHROM, SLICE, SLOT ; Patterns, Banks : touches PTN et BANK.
        enum class Pads { Steps, Tracks, Play, Scene, Chain, Freeze, Patterns, Banks };

        // Un sous-onglet de l'écran : une page d'encodeurs.
        struct SubPage
        {
            juce::String name;
            int page = -1;
        };

        float scale() const noexcept;
        juce::Point<float> toBase (juce::Point<float>) const noexcept;
        Hit hitAt (juce::Point<float> basePos) const;
        juce::Rectangle<float> boundsOf (const Hit&) const;
        juce::String hintFor (const Hit&) const;

        Pads pads() const;
        std::vector<SubPage> subPages() const;
        std::optional<int> extraKnob() const; // septième réglage de la page (SEND, HCUT)
        bool sampleButtons() const;           // SLOTS, LOAD, EDIT sur l'écran d'une piste à sample
        bool pickupButtons() const;           // MON ON / OFF sur l'écran d'un Pickup

        static juce::String modeName (int mode);
        static void drawModeIcon (juce::Graphics&, int mode, float x, float y, float size);
        static void drawPiano (juce::Graphics&, juce::Rectangle<float> area, float size);
        int menuItems() const;
        void openMenu (Menu which, bool held); // held : ouvert au clavier, fermé au relâchement
        void closeMenu (bool apply);
        void pressMenu (juce::Point<float> basePos);
        void drawMenu (juce::Graphics&) const;

        // Fenêtre PRESET / KIT (HardwarePresetMenu.cpp) et navigateur (HardwarePresets.cpp, -Input.cpp).
        static int presetMenuItems() noexcept;
        void choosePresetMenu (int item);
        void stepPresetColumn();
        void pressPresetMenu (juce::Point<float> basePos);
        void drawPresetMenu (juce::Graphics&) const;
        Hit presetHit (juce::Point<float> basePos) const;
        void pressPreset (const Hit&, const juce::MouseEvent&);
        void setUpPresetEntry();
        void drawPresets (juce::Graphics&) const;
        void drawPresetPanel (juce::Graphics&) const;

        // HardwareOcta.cpp : mode Octatrack.
        void openOctaList();
        void closeOcta();
        bool machinePanelShown() const;
        void syncOcta();
        std::optional<Hit> octaHit (juce::Point<float> basePos) const;
        static juce::Rectangle<float> octaBounds (const Hit&);
        void pressOcta (const Hit&);
        void goToRow();
        bool scrollOctaList (juce::Point<float> basePos, int rows); // false : liste fermée ou pointeur ailleurs
        bool handleOctaKey (const juce::KeyPress&);                 // Échap, Entrée, haut / bas
        void drawOctaFrame (juce::Graphics&) const;
        void drawOctaBadge (juce::Graphics&) const;
        void drawOctaList (juce::Graphics&) const;
        void drawMachinePanel (juce::Graphics&) const;

        // HardwareExport.cpp : export du Set (mode Octatrack).
        bool setExportShown() const;
        std::optional<Hit> setExportHit (juce::Point<float> basePos) const;
        void pressSetExport (const Hit&);
        bool scrollSetExport (juce::Point<float> basePos, int rows); // false : rien à défiler
        void drawSetExport (juce::Graphics&) const;

        // HardwareDeck.cpp : le grand écran et les niveaux du mixer.
        static juce::Rectangle<float> levelKnob (int track) noexcept;
        static juce::Rectangle<float> muteKey (int track) noexcept;
        static juce::Rectangle<float> soloKey (int track) noexcept;
        bool deckOpen() const;
        void closeDeck();
        void toggleMixerView();
        void drawDeck (juce::Graphics&) const;

        // HardwareEntry.cpp : valeur tapée au clavier.
        struct EntryTarget
        {
            int track = 0, page = 0, step = -1;
            bool operator== (const EntryTarget&) const = default;
        };

        static void styleEntry (juce::TextEditor&);
        void setUpEntry();
        void openEntry (int cellIndex);
        void closeEntry (bool apply);

        void press (const Hit&, const juce::MouseEvent&);
        void pressPage (int key);
        void pressPad (int index, const juce::MouseEvent&);
        void paintStep (int key);
        void pressTrackKey (int track, const juce::MouseEvent&);
        void pressScreen (const Hit&, const juce::MouseEvent&);
        void startKnob (int knob, const juce::MouseEvent&);

        void drawTop (juce::Graphics&) const;
        void drawStrip (juce::Graphics&) const;   // les 16 pistes de l'écran : sélection, état, vu-mètres
        void drawControls (juce::Graphics&) const; // les six encodeurs
        void drawCrossfader (juce::Graphics&) const;
        void drawSections (juce::Graphics&) const; // titres des groupes de touches
        void drawPageKeys (juce::Graphics&) const;
        void drawTransport (juce::Graphics&) const;
        void drawPads (juce::Graphics&) const;
        void drawTrackPad (juce::Graphics&, int index) const;

        // HardwareSequencer.cpp : la vue grille.
        bool sequencer() const; // le séquenceur tient la place des pads (en CHROM, SLICE, SLOT : une ligne est les pads)
        std::optional<Hit> sequencerHit (juce::Point<float> basePos) const;
        void pressSequencer (const Hit&, const juce::MouseEvent&);
        void pressCell (int track, int column, const juce::MouseEvent&);
        void drawSequencer (juce::Graphics&) const;
        void drawSequencerRow (juce::Graphics&, int track) const;
        void drawSequencerName (juce::Graphics&, int track, bool current, bool audible) const;
        void drawSequencerCell (juce::Graphics&, int track, int column) const;
        void drawCellPad (juce::Graphics&, juce::Rectangle<float> cell, int column, bool trig) const;

        // HardwareEntry.cpp : tempo tapé au clavier (double-clic sur le tempo).
        void setUpTempoEntry();
        void openTempoEntry();
        void closeTempoEntry (bool apply);
        juce::String statusInfo() const; // l'écran au-dessus des pads, au repos
        void drawScreen (juce::Graphics&) const;
        void drawCells (juce::Graphics&, const ScreenInfo&) const;
        void drawFooter (juce::Graphics&) const;
        void drawMemory (juce::Graphics&, juce::Rectangle<float> line) const; // RAM utilisée et restante
        void drawMidiGraph (juce::Graphics&, const ScreenInfo&) const;         // machine MIDI (HardwareScreen.cpp)
        void screenButton (juce::Graphics&, Zone, const juce::String& label, bool on = false) const;
        void key (juce::Graphics&, const Hit&, const juce::String& label, const KeyLook&, const juce::String& sub = {},
                  Icon = Icon::None, bool teal = false) const;

        // HardwareFire.cpp
        struct FireHeld { Hit hit {}; bool held = false; };
        std::optional<Hit> fireKey (int n) const;          // moitié droite, 0..31 ; vide : pad sans fonction
        void fireDown (int pad, const Hit&, int modifiers, bool momentary);
        void fireUp (int pad);
        void fireTurn (int cc, int delta);
        void releaseFire();
        void turnKnob (int knob, int delta, bool fine);    // un cran d'encodeur (Fire ou SL) ; fine : quatre fois plus doux
        void turnTempo (int delta);

        static Hit slSoftKey (int n);
        int slGroup() const;                               // 0 ou 8 : les huit pistes des boutons et des curseurs
        void slFaderMoved (int fader, float value);
        void releaseSl();

        bool slOn = false, slShift = false, slAlt = false, slHeard = false;
        int slTicks = 0, slResend = 0, slFaderShown = -1, slFaderTicks = 0, slMessageTicks = 0, slFaderGroup = 0;
        juce::String slNotified;
        // Curseurs non motorisés : un curseur n'agit qu'après avoir rejoint la valeur affichée.
        std::array<float, 8> slFaderAt { -1, -1, -1, -1, -1, -1, -1, -1 }, slFaderSet {};
        std::array<bool, 8> slCaught {};
        SlDevice::State slState = SlDevice::State::closed;

        bool fireOn = false, fireShift = false, fireAlt = false;
        int fireTicks = 0, fireBank = 0, fireKnob = -1, fireKnobTicks = 0, fireLastPlayed = -1;
        float fireKnobValue = 0.0f;
        std::uint64_t fireMerge = 3'000'000;               // gestes du Fire : une étape d'undo chacun
        std::array<FireHeld, 272> fireHeld {};             // par note du Fire, puis boutons et pads du SL
        FireDevice::State fireState = FireDevice::State::closed;
        mutable std::map<std::pair<int, int>, KeyLook> fireLooks; // dernier aspect dessiné de chaque touche

        DecaTrackEditor& editor;
        Menu menu = Menu::None;
        int menuIndex = 0;     // ligne choisie du menu ouvert
        bool menuHeld = false; // ouvert par Maj + flèche ou P tenu
        Drag drag = Drag::None;
        Hit pressed {};
        bool paintValue = false; // glisser : poser ou enlever
        int dragKnob = 0;
        std::uint64_t mergeId = 0;
        int dragTrack = 0; // niveau du mixer en cours de réglage
        bool octaList = false, machinePanel = false; // mode Octatrack : ce que montre l'écran à la place
        int octaRow = 0, octaScroll = 0;
        int exportScroll = 0; // rapport de l'export : première ligne montrée
        int panelTrack = 0, panelPage = 0;           // choix de la machine : fermé si l'une change
        int arpStep = -1;       // machine MIDI, ARP SETUP : pas pressé
        bool arpMoved = false;  // le glisser a changé son décalage (sinon le relâchement l'active ou l'éteint)
        float arpStartY = 0.0f;
        InspectorView deck;
        juce::TextEditor entry, presetEntry, tempoEntry;
        EntryTarget entryTarget {};
        int entryKnob = 0;
        float dragStartValue = 0.0f;
        float dragStartY = 0.0f;
        juce::String hint;
        juce::SharedResourcePointer<PanelAssets> assets; // gardées tant que la fenêtre est ouverte

        std::unique_ptr<juce::Component> fireHelp, slHelp;
        FireDevice fireDevice;                             // en dernier : fermés avant le reste
        SlDevice slDevice;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HardwareView)
    };
}
