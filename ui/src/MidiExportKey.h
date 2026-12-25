#pragma once

#include "PanelLayout.h"

#include <decatrack/core/midi/PatternExport.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>

namespace decatrack
{
    // Touche MIDI (module 2.13), posée sur la touche dessinée par l'éditeur. La glisser dépose un
    // fichier .mid temporaire dans le DAW ou l'explorateur ; un clic ouvre le menu (contenu,
    // passages, « Export .mid file... » quand l'hôte refuse le dépôt).
    class MidiExportKey final : public juce::Component
    {
    public:
        // Ce que l'éditeur montre au moment du geste.
        struct Source
        {
            model::Project project;
            int patternId = 0;
            int track = 0;           // piste choisie
            bool trackOnly = false;  // FUNC : la piste choisie seule, pour ce geste
            bool fill = false;
            float crossfader = 0.0f;
            std::string projectName; // UTF-8, vide : pas encore enregistré
        };

        MidiExportKey (ui::Control control, std::function<Source()> source,
                       std::function<void (const juce::String&)> message);

        // Place la touche : bornes du panneau x échelle.
        void place (float scale);
        void moveTo (juce::Rectangle<float> panelBounds, float scale); // façade ou grille
        bool hardware = false; // sur la façade : son habillage

        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;

    private:
        struct Export
        {
            midifile::ExportOptions options;
            std::string name; // nom de fichier proposé, sans extension
        };

        Export prepare (const Source&) const;
        bool writeTo (const juce::File&, const Source&, const Export&); // false : rien à exporter ou échec
        void startDrag();
        void showMenu();
        void chooseFile();
        void release();

        ui::Control control;
        std::function<Source()> source;
        std::function<void (const juce::String&)> message;
        std::unique_ptr<juce::FileChooser> chooser;
        Source held {}; // lu à l'enfoncement
        float scale = 1.0f;
        bool down = false, dragged = false;

        // Réglages du menu, gardés tant que la fenêtre est ouverte.
        bool trackOnly = false;
        bool wholeChain = true;
        int cycles = midifile::kAutoCycles;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MidiExportKey)
    };
}
