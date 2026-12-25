#include <decatrack/core/session/ProjectSession.h>
#include <decatrack/core/session/PatternEditing.h>

#include <memory>

namespace decatrack::session
{
    ProjectSession::ProjectSession (rt::SnapshotExchange<model::Project>& projectExchange,
                                    sample::SampleManager& sampleManager, model::Project initial)
        : exchange (projectExchange), samples (sampleManager), history (std::move (initial))
    {
        savedState = history.current();
        publish();
    }

    bool ProjectSession::undo()
    {
        if (! history.undo())
            return false;

        publish();
        return true;
    }

    bool ProjectSession::redo()
    {
        if (! history.redo())
            return false;

        publish();
        return true;
    }

    bool ProjectSession::select (const model::PatternSelection& selection)
    {
        if (! history.setSelection (selection))
            return false;

        publish();
        return true;
    }

    bool ProjectSession::setSceneMute (int side, bool muted)
    {
        if (! history.setSceneMute (side, muted))
            return false;

        publish();
        return true;
    }

    void ProjectSession::audition (const model::Project& other)
    {
        auditioning = true;
        syncSamples (other);
        exchange.publish (std::make_unique<model::Project> (other));
    }

    void ProjectSession::endAudition()
    {
        if (auditioning)
            publish();
    }

    void ProjectSession::publish()
    {
        auditioning = false;
        // Les samples d'abord : le projet publié désigne des slots déjà demandés.
        syncSamples (history.current());
        exchange.publish (std::make_unique<model::Project> (history.current()));
    }

    void ProjectSession::syncSamples (const model::Project& project)
    {
        for (int slot = 0; slot < kNumFlexSlots; ++slot)
        {
            const auto& wanted = project.flexSample (slot);
            auto& requested = requestedFlex[static_cast<std::size_t> (slot)];

            if (wanted == requested)
                continue;

            if (wanted.empty())
                samples.unload (sample::SlotKind::Flex, slot);
            else
                samples.loadFlex (slot, pathFromUtf8 (wanted));

            requested = wanted;
        }

        for (int slot = 0; slot < kNumStaticSlots; ++slot)
        {
            const auto& wanted = project.staticSample (slot);
            auto& requested = requestedStatic[static_cast<std::size_t> (slot)];

            if (wanted == requested)
                continue;

            if (wanted.empty())
                samples.unload (sample::SlotKind::Static, slot);
            else
                samples.loadStatic (slot, pathFromUtf8 (wanted));

            requested = wanted;
        }
    }
}
