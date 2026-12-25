#pragma once

#include "PanelRenderer.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace decatrack
{
    class DecaTrackEditor;
}

namespace decatrack::ui
{

    // Le grand écran de la façade : mixer, liste des slots, éditeur de sample et navigateur, posés sur
    // l'écran et les encodeurs. Fermé, il ne dessine rien. Onglets et ligne du pas : InspectorView.cpp et
    // InspectorStrip.cpp ; souris : InspectorInput.cpp. Positions dans son repère (area()).
    class InspectorView final : public juce::Component
    {
    public:
        // showHint : la ligne d'aide de la façade.
        InspectorView (DecaTrackEditor&, std::function<void (const juce::String&)> showHint);

        // area() : l'espace où le grand écran est dessiné et où ses positions sont écrites.
        static constexpr float kShiftY = -96.0f;  // menus : de ce repère à celui de la fenêtre
        static constexpr float kChipTop = 476.0f; // flèches de page, sous les vues
        static juce::Rectangle<float> area() noexcept { return { 18.0f, 209.0f, 1264.0f, 300.0f }; }
        static juce::Rectangle<float> onScreen (juce::Rectangle<float> r) noexcept { return r.translated (0.0f, kShiftY); }

        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override; // zoom des slices
        void scrollMenu (int count, int delta); // liste du cadre de l'éditeur de sample (molette, flèches)

        void toggleMixer() noexcept { mixerShown = ! mixerShown; }
        bool mixerOpen() const noexcept { return mixerShown; }
        bool mixerView() const { return view() == View::Mixer; }
        bool isOpen() const { return view() != View::Closed; }
        int slotCellInContent (juce::Point<float> contentPos) const; // vue SLOTS : case visée, ou -1

    private:
        enum class Zone { None, Tab, StepText, MicroEarly, CondPrev, CondNext, MicroLate, Clear, Slide, Trigless, OneShot, Knob,
                          StripPrev, StripNext, StripDone };
        enum class Strip { Step, Scene, Chrom, Slice, Slot, Freeze, Chain };
        enum class View { Closed, Slices, Slots, Mixer, Browser }; // InspectorViews.cpp, InspectorMixer.cpp, InspectorBrowser.cpp

        struct Hit
        {
            Zone zone = Zone::None;
            int panel = 0; // onglet, ou piste du mixer
            int knob = 0;  // encodeur de l'éditeur de sample
        };

        enum class Drag { None, Knob, Marker, Zoom, Attr, Balance, Swing, TrackSwing, Channel, Length, CueLevel, InputGain, InputDirect, ChainAfter, TrackScale, PreviewLevel };

        int dragPair = 0; // paire d'entrées (A B, C D) du réglage en cours (Drag::InputGain, InputDirect)
        int shownTab() const;              // 0 SRC, 1 AMP, 2 LFO, 3 FX, d'après la page des encodeurs
        static juce::Rectangle<float> headerKey (Zone) noexcept;
        static juce::Rectangle<float> tabKey (int tab) noexcept;

        juce::Point<float> toBase (juce::Point<float>) const noexcept;
        Hit hitAt (juce::Point<float> basePos) const;

        void drawHeader (juce::Graphics&) const;
        Strip strip() const;                       // InspectorStrip.cpp
        void pressStrip (const Hit&);
        void drawStrip (juce::Graphics&) const;
        void drawStepInfo (juce::Graphics&) const;

        View view() const;
        void pressSlices (juce::Point<float> basePos, const juce::MouseEvent&);
        void dragSlices (juce::Point<float> basePos, const juce::MouseEvent&);
        void drawSlices (juce::Graphics&) const;
        void pressBrowser (juce::Point<float> basePos); // InspectorBrowser.cpp
        void dragBrowser (juce::Point<float> basePos, const juce::MouseEvent&);
        void releaseBrowser (const juce::MouseEvent&);
        void doubleClickBrowser (juce::Point<float> basePos);
        void wheelBrowser (juce::Point<float> basePos, float delta);
        void drawBrowser (juce::Graphics&) const;
        void pressSlots (juce::Point<float> basePos);
        void drawSlots (juce::Graphics&) const;
        void pressMixer (juce::Point<float> basePos, bool shift);
        void dragMixer (juce::Point<float> basePos);
        void resetMixer (juce::Point<float> basePos);
        void drawMixer (juce::Graphics&) const;
        template <typename Fn> void editMix (int track, const char* what, Fn&& change);

        DecaTrackEditor& editor;
        std::function<void (const juce::String&)> setHint;
        Drag drag = Drag::None;
        Hit pressed {};
        std::uint64_t mergeId = 0;
        float dragStartValue = 0.0f;
        float dragStartY = 0.0f;
        bool mixerShown = false;
        int browserDrag = -1;          // ligne du navigateur qu'on glisse vers une piste
        juce::Point<float> dragStart;
        bool zoomMoved = false;
        int attrSteps = 0; // ATTR : crans déjà appliqués pendant le glisser
        juce::Point<float> zoomStart;
        float zoomFrom = 1.0f, zoomAnchor = 0.0f;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (InspectorView)
    };
}
