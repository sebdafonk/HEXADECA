#include "HardwareView.h"
#include "HardwareGeometry.h"
#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "grid/GridStyle.h"

#include <decatrack/core/session/ControlMapping.h>

// Façade matérielle : le grand écran (mixer, liste des slots, éditeur de sample). C'est le panneau de la grille,
// posé sur l'écran, les pistes et les encodeurs : mêmes réglages et mêmes gestes, rien en double. Au mixer,
// les niveaux, mute et solo des pistes, qui sont sur les lignes de la grille, sont dessous.
namespace decatrack::ui
{
    using grid::font;
    using grid::lcd;
    using grid::mono;
    using grid::text;

    namespace
    {
        constexpr float kDeckWidth = 1110.0f;
        constexpr float kDeckLeft = 154.0f, kMixerTop = 102.0f, kViewTop = 180.0f;

        float deckScale() noexcept { return kDeckWidth / InspectorView::area().getWidth(); }

        // Centre de la colonne d'une piste, comme dans InspectorMixer.cpp.
        float columnCentre (int track) noexcept
        {
            const float width = InspectorView::area().getWidth() / (float) kTracksPerGroup; // un lot de 8 pistes
            return kDeckLeft + ((float) (track % kTracksPerGroup) + 0.5f) * width * deckScale();
        }
    }

    juce::Rectangle<float> HardwareView::levelKnob (int track) noexcept
    {
        return { columnCentre (track) - 26.0f, 388.0f, 52.0f, 52.0f };
    }

    juce::Rectangle<float> HardwareView::muteKey (int track) noexcept { return { columnCentre (track) - 50.0f, 468.0f, 47.0f, 30.0f }; }
    juce::Rectangle<float> HardwareView::soloKey (int track) noexcept { return { columnCentre (track) + 3.0f, 468.0f, 47.0f, 30.0f }; }

    bool HardwareView::deckOpen() const { return deck.isOpen(); }

    // Appelée à chaque geste et par le minuteur de l'éditeur : le clavier ouvre ou ferme aussi ces vues.
    void HardwareView::syncDeck()
    {
        const bool open = deckOpen();

        if (open)
        {
            const auto bounds = juce::Rectangle<float> (kDeckLeft, deck.mixerView() ? kMixerTop : kViewTop, kDeckWidth,
                                                        InspectorView::area().getHeight() * deckScale());
            deck.setBounds (toWindow (bounds, scale()).toNearestInt());
        }

        if (open != deck.isVisible())
        {
            deck.setVisible (open);
            closeEntry (false);
            repaint();
        }

        syncOcta();
    }

    void HardwareView::closeDeck()
    {
        using Mode = DecaTrackEditor::StepMode;

        editor.closeBrowser();

        if (deck.mixerOpen())
            deck.toggleMixer();

        if (editor.sliceEditor || editor.stepMode == Mode::Slots)
            editor.setStepMode (Mode::Trig);

        syncDeck();
    }

    // MIX : le mixer ; appuyé de nouveau, retour à l'écran.
    void HardwareView::toggleMixerView()
    {
        const bool wasMixer = deckOpen() && deck.mixerView();
        closeDeck();

        if (! wasMixer)
            deck.toggleMixer();

        syncDeck();
    }

    int HardwareView::slotCellAt (juce::Point<float> p) const
    {
        if (! deck.isVisible())
            return -1;

        const auto window = (p + juce::Point<float> (kContentLeft, 0.0f)) * scale();
        const auto local = window - deck.getPosition().toFloat();
        return deck.slotCellInContent (local * (InspectorView::area().getWidth() / (float) deck.getWidth()) + InspectorView::area().getPosition());
    }

    void HardwareView::drawDeck (juce::Graphics& g) const
    {
        lcd (g, hw::kDeck);

        if (! deck.mixerView()) // slots, éditeur de sample : la RAM reste à l'écran
        {
            drawMemory (g, hw::kMemory.withY (140.0f));
            return;
        }

        for (int t = editor.firstShownTrack(); t < juce::jmin (kNumTracks, editor.firstShownTrack() + kTracksPerGroup); ++t)
        {
            const auto& mix = editor.project.trackMix (t);
            const auto knob = levelKnob (t);
            drawKnob (g, { ControlKind::Knob, knob, {}, {}, kKnobLevel }, session::levelDbToKnob (mix.levelDb));
            drawMeter (g, { knob.getX() - 14.0f, knob.getY() + 2.0f, 6.0f, knob.getHeight() - 4.0f },
                       editor.meterLevels[(size_t) t], editor.clipHold[(size_t) t] > 0);
            text (g, juce::String (session::formatLevelDb (mix.levelDb)), { knob.getX() - 30.0f, 446.0f, knob.getWidth() + 60.0f, 16.0f },
                  mono (12.0f), colours::lcdInk);

            KeyLook mute, solo;
            mute.light = colours::red;
            mute.glow = mix.mute ? 1.0f : 0.0f;
            solo.glow = mix.solo ? 1.0f : 0.0f;
            key (g, { Zone::MuteKey, t }, "M", mute);
            key (g, { Zone::SoloKey, t }, "S", solo);
        }

        text (g, "LEVEL", { hw::kDeck.getX() + 6.0f, 352.0f, 60.0f, 16.0f }, font (11.0f, true), colours::teal);
    }
}
