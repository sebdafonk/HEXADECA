#include <decatrack/core/model/ProjectHistory.h>

namespace decatrack::model
{
    namespace
    {
        // Hors de l'undo : la sélection, le nom et les réglages de jeu du crossfader ne changent pas.
        void keepPlaySettings (Project& restored, const Project& current)
        {
            restored.selection = current.selection;
            restored.name = current.name;
            restored.crossfader = current.crossfader;
            restored.sceneMute = current.sceneMute;
        }
    }

    ProjectHistory::ProjectHistory (Project initial, std::size_t maxUndoSteps)
        : state (std::move (initial)),
          maxUndo (maxUndoSteps > 0 ? maxUndoSteps : 1)
    {
    }

    bool ProjectHistory::commit (Project next, std::string_view label, std::uint64_t mergeId)
    {
        if (next == state)
            return false;

        const bool merge = mergeId != 0 && mergeId == openMergeId && ! undoStack.empty();

        if (! merge)
        {
            undoStack.push_back ({ std::move (state), std::string (label) });

            while (undoStack.size() > maxUndo)
                undoStack.pop_front();
        }

        state = std::move (next);
        redoStack.clear();
        openMergeId = mergeId;
        ++revisionCounter;
        return true;
    }

    bool ProjectHistory::undo()
    {
        if (undoStack.empty())
            return false;

        auto entry = std::move (undoStack.back());
        undoStack.pop_back();

        keepPlaySettings (entry.project, state);
        redoStack.push_back ({ std::move (state), entry.label });
        state = std::move (entry.project);

        openMergeId = 0;
        ++revisionCounter;
        return true;
    }

    bool ProjectHistory::redo()
    {
        if (redoStack.empty())
            return false;

        auto entry = std::move (redoStack.back());
        redoStack.pop_back();

        keepPlaySettings (entry.project, state);
        undoStack.push_back ({ std::move (state), entry.label });
        state = std::move (entry.project);

        openMergeId = 0;
        ++revisionCounter;
        return true;
    }

    bool ProjectHistory::setSelection (const PatternSelection& selection)
    {
        auto normalised = normalisedSelection (selection);

        if (normalised == state.selection)
            return false;

        state.selection = std::move (normalised);
        openMergeId = 0;
        ++revisionCounter;
        return true;
    }

    bool ProjectHistory::setSceneMute (int side, bool muted) noexcept
    {
        if (! isValidSceneSide (side) || state.sceneMute[static_cast<std::size_t> (side)] == muted)
            return false;

        state.sceneMute[static_cast<std::size_t> (side)] = muted;
        openMergeId = 0;
        ++revisionCounter;
        return true;
    }

    std::string_view ProjectHistory::undoLabel() const noexcept
    {
        return undoStack.empty() ? std::string_view() : std::string_view (undoStack.back().label);
    }

    std::string_view ProjectHistory::redoLabel() const noexcept
    {
        return redoStack.empty() ? std::string_view() : std::string_view (redoStack.back().label);
    }

    bool ProjectHistory::setName (const std::string& name)
    {
        if (name == state.name)
            return false;

        state.name = name;
        openMergeId = 0;
        ++revisionCounter;
        return true;
    }

    void ProjectHistory::reset (Project project)
    {
        state = std::move (project);
        undoStack.clear();
        redoStack.clear();
        openMergeId = 0;
        ++revisionCounter;
    }
}
