#include <decatrack/core/session/PatternEditing.h>
#include <decatrack/core/session/ProjectSession.h>

#include <utility>

// Fichiers de projet et état rendu à l'hôte (module 2.12).
namespace decatrack::session
{
    void ProjectSession::replace (model::Project project, std::string newFile, bool unsaved)
    {
        history.reset (std::move (project));
        file = std::move (newFile);

        if (unsaved)
            savedState.reset();
        else
            savedState = history.current();

        forgetFailedSamples(); // un fichier revenu depuis est rechargé
        publish();
    }

    void ProjectSession::reset (model::Project project)
    {
        replace (std::move (project), {}, false);
    }

    void ProjectSession::adopt (model::Project project)
    {
        replace (std::move (project), {}, true);
    }

    std::vector<std::uint8_t> ProjectSession::save() const
    {
        return model::encodeState (history.current(), { file, modified() });
    }

    model::LoadError ProjectSession::load (std::span<const std::uint8_t> bytes)
    {
        auto state = model::decodeState (bytes);

        if (state.result.ok())
            replace (std::move (state.result.project), std::move (state.link.file), state.link.unsaved);

        return state.result.error;
    }

    bool ProjectSession::modified() const
    {
        if (! savedState)
            return true;

        auto saved = *savedState; // copie bon marché (copy-on-write)
        saved.name = history.current().name;

        if (saved.selection.chain == history.current().selection.chain)
            saved.selection = history.current().selection; // le pattern choisi ne compte pas

        saved.crossfader = history.current().crossfader; // ni les réglages de jeu du crossfader
        saved.sceneMute = history.current().sceneMute;

        return ! (saved == history.current());
    }

    model::LoadError ProjectSession::openFile (const std::filesystem::path& path)
    {
        const auto bytes = model::readProjectBytes (path);

        if (! bytes)
            return model::LoadError::Unreadable;

        auto result = model::decodeProject (*bytes, path.parent_path());

        if (result.ok())
        {
            result.project.name = utf8FromPath (path.stem());
            replace (std::move (result.project), utf8FromPath (path), false);
        }

        return result.error;
    }

    bool ProjectSession::saveFile (const std::filesystem::path& path)
    {
        auto content = history.current();
        content.name = utf8FromPath (path.stem());

        if (! model::writeFileAtomically (path, model::encodeProject (content, path.parent_path())))
            return false;

        history.setName (content.name); // l'audio ne lit pas le nom : rien à publier
        file = utf8FromPath (path);
        savedState = history.current();
        return true;
    }

    int ProjectSession::forgetFailedSamples()
    {
        int count = 0;

        const auto forget = [&] (auto& requested, sample::SlotKind kind)
        {
            for (std::size_t slot = 0; slot < requested.size(); ++slot)
                if (! requested[slot].empty()
                    && samples.status (kind, static_cast<int> (slot)).state == sample::SlotState::Failed)
                {
                    requested[slot].clear();
                    ++count;
                }
        };

        forget (requestedFlex, sample::SlotKind::Flex);
        forget (requestedStatic, sample::SlotKind::Static);
        return count;
    }

    int ProjectSession::retryFailedSamples()
    {
        const int count = forgetFailedSamples();

        if (count > 0)
            syncSamples (history.current());

        return count;
    }
}
