#pragma once

#include <decatrack/core/external/SetImport.h>
#include <decatrack/core/sample/SampleManager.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <atomic>
#include <functional>
#include <mutex>
#include <vector>

namespace decatrack::ui
{
    // Import d'un Set externe : voile sur toute la fenêtre (rien d'autre ne se clique), étape en cours,
    // barre et pourcentage. La conversion tourne sur son propre thread ; puis on attend que les
    // samples des slots soient chargés. Détruit pendant la conversion : elle est abandonnée.
    class ImportOverlay final : public juce::Component,
                                private juce::Thread,
                                private juce::Timer
    {
    public:
        struct Slot
        {
            sample::SlotKind kind = sample::SlotKind::Flex;
            int slot = 0;
        };

        // Toutes appelées sur le thread message.
        struct Callbacks
        {
            // Conversion finie, réussie ou non : adopte le projet et renvoie les slots à attendre.
            std::function<std::vector<Slot> (external::ImportResult&&)> converted;
            std::function<sample::SlotState (Slot)> state;
            std::function<void()> finished; // peut détruire le voile
        };

        ImportOverlay (juce::String setName, std::filesystem::path folder, external::ImportOptions, Callbacks);
        ~ImportOverlay() override;

        void paint (juce::Graphics&) override;

    private:
        void run() override;
        void timerCallback() override;
        void showLoading();

        const juce::String name;
        const std::filesystem::path folder;
        external::ImportOptions options;
        Callbacks callbacks;

        // Thread d'import -> thread message.
        std::mutex progressMutex;
        external::ImportProgress progress;
        external::ImportResult result; // lu après conversionDone
        std::atomic<bool> conversionDone { false };

        bool loading = false;
        std::vector<Slot> slots; // à attendre
        juce::String stage;
        float fraction = 0.0f;   // de tout l'import, 0..1
    };
}
