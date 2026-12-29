#include "SetExportJob.h"

namespace decatrack::ui
{
    SetExportJob::SetExportJob (model::Project p, std::filesystem::path folder, std::vector<std::string> alsoLeft,
                                std::function<void()> onChange)
        : juce::Thread ("HEXADECA export"), project (std::move (p)), parent (std::move (folder)), changed (std::move (onChange))
    {
        options.alsoLeft = std::move (alsoLeft);
        options.progress = [this] (const external::SetExportProgress& progress)
        {
            steps.store (progress.done);
            total.store (progress.total);
            return ! threadShouldExit();
        };

        startThread();
        startTimerHz (20);
    }

    SetExportJob::~SetExportJob()
    {
        stopTimer();
        stopThread (-1); // jamais tué : l'export s'arrête à son prochain point de suivi
    }

    void SetExportJob::run()
    {
        exported = external::exportSet (project, parent, options);
        done.store (true, std::memory_order_release);
    }

    void SetExportJob::timerCallback()
    {
        if (finished())
            stopTimer();

        changed();
    }
}
