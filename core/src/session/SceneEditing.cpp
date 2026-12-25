#include <decatrack/core/session/SceneEditing.h>

#include <utility>

namespace decatrack::session
{
    namespace
    {
        bool validScene (int bank, int part, int scene) noexcept
        {
            return model::isValidBank (bank) && model::isValidPartIndex (part) && model::isValidScene (scene);
        }

        const model::Scene& sceneOf (const model::Project& project, int bank, int part, int scene)
        {
            return project.part (bank, part).scene (scene);
        }

        // La part n'est copiée (et le projet changé) que si la scène change.
        template <typename EditFn>
        bool changeScene (model::Project& project, int bank, int part, int scene, EditFn&& edit)
        {
            if (! validScene (bank, part, scene))
                return false;

            auto edited = sceneOf (project, bank, part, scene);
            edit (edited);

            if (edited == sceneOf (project, bank, part, scene))
                return false;

            project.editPart (bank, part).scene (scene) = std::move (edited);
            return true;
        }
    }

    int sideScene (const model::Project& project, int bank, int part, int side)
    {
        if (! model::isValidBank (bank) || ! model::isValidPartIndex (part) || ! model::isValidSceneSide (side))
            return 0;

        return project.part (bank, part).sideScene[static_cast<std::size_t> (side)];
    }

    bool assignScene (model::Project& project, int bank, int part, int side, int scene)
    {
        if (! validScene (bank, part, scene) || ! model::isValidSceneSide (side)
            || sideScene (project, bank, part, side) == scene)
            return false;

        project.editPart (bank, part).sideScene[static_cast<std::size_t> (side)] = scene;
        return true;
    }

    float sceneParamValue (const model::Project& project, int bank, int part, int scene, int track, model::ParamId id)
    {
        if (! validScene (bank, part, scene) || ! model::isValidTrack (track))
            return model::paramInfo (id).defaultValue;

        const auto* lock = sceneOf (project, bank, part, scene).find (track, id);
        return lock != nullptr ? lock->value : project.part (bank, part).track (track).param (id);
    }

    bool isSceneLocked (const model::Project& project, int bank, int part, int scene, int track, model::ParamId id)
    {
        return validScene (bank, part, scene) && sceneOf (project, bank, part, scene).find (track, id) != nullptr;
    }

    bool sceneUsed (const model::Project& project, int bank, int part, int scene)
    {
        return validScene (bank, part, scene) && ! sceneOf (project, bank, part, scene).empty();
    }

    bool setSceneLock (model::Project& project, int bank, int part, int scene, int track, model::ParamId id, float value)
    {
        return changeScene (project, bank, part, scene, [&] (model::Scene& s) { s.set (track, id, value); });
    }

    bool clearSceneLock (model::Project& project, int bank, int part, int scene, int track, model::ParamId id)
    {
        return changeScene (project, bank, part, scene, [&] (model::Scene& s) { s.remove (track, id); });
    }

    bool clearSceneTrack (model::Project& project, int bank, int part, int scene, int track)
    {
        return changeScene (project, bank, part, scene, [&] (model::Scene& s) { s.removeTrack (track); });
    }

    bool clearScene (model::Project& project, int bank, int part, int scene)
    {
        return changeScene (project, bank, part, scene, [] (model::Scene& s) { s.locks.clear(); });
    }

    void copyScene (const model::Project& project, int bank, int part, int scene, Clipboard& clipboard)
    {
        if (validScene (bank, part, scene))
            clipboard.scene = sceneOf (project, bank, part, scene);
    }

    bool pasteScene (model::Project& project, int bank, int part, int scene, const Clipboard& clipboard)
    {
        return clipboard.scene
               && changeScene (project, bank, part, scene, [&] (model::Scene& s) { s = *clipboard.scene; });
    }
}
