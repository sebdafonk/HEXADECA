#pragma once

#include <decatrack/core/external/SetExport.h>
#include <juce_events/juce_events.h>

#include <atomic>
#include <functional>

namespace decatrack::ui
{
    // Export d'un Set sur son propre thread, avec une copie du projet. changed est appelé sur le thread
    // message pendant le travail et à la fin. Détruit avant la fin (fenêtre fermée) : abandonné.
    class SetExportJob final : private juce::Thread,
                               private juce::Timer
    {
    public:
        SetExportJob (model::Project project, std::filesystem::path parent, std::vector<std::string> alsoLeft,
                      std::function<void()> changed);
        ~SetExportJob() override;

        bool finished() const noexcept { return done.load (std::memory_order_acquire); }
        int stepsDone() const noexcept { return steps.load(); }
        int stepsTotal() const noexcept { return total.load(); }

        // Lu seulement une fois finished().
        const external::SetExportResult& result() const noexcept { return exported; }

    private:
        void run() override;
        void timerCallback() override;

        const model::Project project;
        const std::filesystem::path parent;
        external::SetExportOptions options;
        std::function<void()> changed;
        external::SetExportResult exported;
        std::atomic<int> steps { 0 }, total { 0 };
        std::atomic<bool> done { false };
    };
}
