#include <decatrack/core/render/DemoProject.h>

#include <initializer_list>

namespace decatrack::render
{
    namespace
    {
        void addTrigs (model::Pattern& pattern, int track, std::initializer_list<int> steps,
                       model::TrigType type = model::TrigType::Sample)
        {
            if (! model::isValidTrack (track))
                return;

            for (const int s : steps)
                pattern.step (track, s).trig = type;
        }
    }

    model::Project makeDemoProject()
    {
        using model::ParamId;

        model::Project project;
        project.name = "Demo";
        project.setTempo (120.0);

        auto& pattern = project.editPattern (0, 0);
        pattern.setLength (16);

        addTrigs (pattern, 0, { 0, 4, 8, 12 });
        addTrigs (pattern, 1, { 4, 12 });
        addTrigs (pattern, 2, { 2, 6, 10, 14 });

        addTrigs (pattern, 3, { 3, 11 });
        pattern.step (3, 3).setLock (ParamId::Pitch, 7.0f);
        pattern.step (3, 11).setLock (ParamId::Pitch, 7.0f);

        addTrigs (pattern, 4, { 7 });
        pattern.step (4, 7).setLock (ParamId::Pan, -1.0f);

        addTrigs (pattern, 5, { 14 }, model::TrigType::Lock);
        pattern.step (5, 14).setLock (ParamId::Volume, 1.0f);

        addTrigs (pattern, 6, { 0 });
        project.editPart (0, pattern.partIndex).track (6).setParam (ParamId::Volume, 0.5f);

        constexpr int lastTrack = 9; // fin du kit d'origine (10 sons) : les empreintes [reference] la visent
        addTrigs (pattern, lastTrack, { 15 });
        pattern.step (lastTrack, 15).setLock (ParamId::Volume, 0.25f);

        return project;
    }
}
