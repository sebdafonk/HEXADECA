#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <decatrack/core/model/ProjectFile.h>
#include <decatrack/core/model/ProjectHistory.h>
#include <decatrack/core/model/ProjectSerializer.h>
#include <decatrack/core/session/SceneEditing.h>

// Scènes (module 2.7) : modèle, interpolation, édition, format. Moteur : SceneRenderTests.cpp.
using namespace decatrack;
using namespace decatrack::session;
using Catch::Approx;
using model::ParamId;

TEST_CASE ("Scene locks are kept sorted and bounded", "[core][model][scenes]")
{
    model::Scene scene;
    CHECK (scene.empty());
    CHECK (scene.set (3, ParamId::Pan, 0.5f));
    CHECK (scene.set (1, ParamId::Volume, 7.0f)); // borné
    CHECK (scene.set (3, ParamId::Pitch, -12.0f));
    CHECK_FALSE (scene.set (3, ParamId::Pitch, -12.0f));
    CHECK_FALSE (scene.set (-1, ParamId::Pitch, 0.0f));
    CHECK_FALSE (scene.set (kNumTracks, ParamId::Pitch, 0.0f));

    REQUIRE (scene.locks.size() == 3);
    CHECK (scene.locks[0].track == 1);
    CHECK (scene.locks[0].value == 1.0f);
    CHECK (scene.locks[1].param == ParamId::Pitch);
    CHECK (scene.locks[2].param == ParamId::Pan);
    CHECK (scene.find (3, ParamId::Pan) != nullptr);
    CHECK (scene.find (2, ParamId::Pan) == nullptr);
    CHECK (scene.usesTrack (1));
    CHECK_FALSE (scene.usesTrack (0));
    CHECK_FALSE (scene.usesTrack (2));

    CHECK (scene.remove (3, ParamId::Pan));
    CHECK_FALSE (scene.remove (3, ParamId::Pan));
    CHECK (scene.removeTrack (3));
    CHECK_FALSE (scene.removeTrack (3));
    CHECK (scene.locks.size() == 1);
}

TEST_CASE ("Scene blend is linear, exponential or switched", "[core][model][scenes]")
{
    CHECK (model::sceneBlend (ParamId::Volume, 0.2f, 1.0f, 0.0f) == 0.2f);
    CHECK (model::sceneBlend (ParamId::Volume, 0.2f, 1.0f, 1.0f) == 1.0f);
    CHECK (model::sceneBlend (ParamId::Volume, 0.2f, 1.0f, 0.5f) == Approx (0.6f));
    CHECK (model::sceneBlend (ParamId::Pan, 0.5f, 0.5f, 0.3f) == 0.5f);

    // Fréquences : moyenne géométrique au milieu, comme la course de l'encodeur. Rate : linéaire (il passe par 0).
    CHECK (model::sceneBlend (ParamId::FilterFreq, 200.0f, 20000.0f, 0.5f) == Approx (2000.0f));
    CHECK (model::sceneBlend (ParamId::Rate, -1.0f, 1.0f, 0.5f) == Approx (0.0f));
    CHECK (model::sceneBlend (ParamId::EqMidFreq, 500.0f, 2000.0f, 0.5f) == Approx (1000.0f));

    // Valeurs discrètes : bascule à mi-course.
    CHECK (model::isDiscreteParam (ParamId::FilterType));
    CHECK (model::isDiscreteParam (ParamId::Fx2Type));
    CHECK (model::isDiscreteParam (ParamId::Lfo2Dest));
    CHECK (model::isDiscreteParam (ParamId::Loop));
    CHECK_FALSE (model::isDiscreteParam (ParamId::Fx1A));
    CHECK_FALSE (model::isDiscreteParam (ParamId::Lfo1Depth));
    CHECK_FALSE (model::isDiscreteParam (ParamId::LfoDesign4));
    CHECK (model::sceneBlend (ParamId::FilterType, 1.0f, 3.0f, 0.49f) == 1.0f);
    CHECK (model::sceneBlend (ParamId::FilterType, 1.0f, 3.0f, 0.5f) == 3.0f);
}

TEST_CASE ("Morphed sound uses the part value for a missing or muted side", "[core][model][scenes]")
{
    model::Part part;
    part.track (0).setParam (ParamId::Volume, 0.4f);
    part.scene (part.sideScene[model::kSceneSideA]).set (0, ParamId::Pitch, -12.0f);
    part.scene (part.sideScene[model::kSceneSideB]).set (0, ParamId::Volume, 1.0f);

    const auto at = [&] (float position, model::SceneMutes muted = {})
    {
        auto sound = part.track (0);
        model::morphSound (model::activeScenes (part, muted), 0, position, sound);
        return sound;
    };

    CHECK (at (0.0f).param (ParamId::Pitch) == -12.0f);
    CHECK (at (0.0f).param (ParamId::Volume) == 0.4f);
    CHECK (at (1.0f).param (ParamId::Pitch) == 0.0f);
    CHECK (at (1.0f).param (ParamId::Volume) == 1.0f);
    CHECK (at (0.5f).param (ParamId::Pitch) == Approx (-6.0f));
    CHECK (at (0.5f).param (ParamId::Volume) == Approx (0.7f));
    CHECK (at (0.0f, { true, false }).param (ParamId::Pitch) == 0.0f);
    CHECK (at (1.0f, { false, true }).param (ParamId::Volume) == 0.4f);
    CHECK (at (0.5f, { true, true }) == part.track (0));

    // Une piste sans lock n'est pas touchée.
    auto other = part.track (1);
    CHECK_FALSE (model::morphSound (model::activeScenes (part, {}), 1, 0.5f, other));
    CHECK (other == part.track (1));
}

TEST_CASE ("Effect knobs switch with the effect type", "[core][model][scenes]")
{
    model::Part part;
    part.track (0).setParam (ParamId::Fx1Type, 1.0f); // delay dans la part
    part.track (0).setParam (ParamId::Fx1A, 0.2f);
    auto& b = part.scene (part.sideScene[model::kSceneSideB]);
    b.set (0, ParamId::Fx1A, 1.0f);

    const auto knobAt = [&] (float position)
    {
        return model::morphedParam (part.track (0), model::activeScenes (part, {}), 0, ParamId::Fx1A, position);
    };

    CHECK (knobAt (0.25f) == Approx (0.4f)); // même type : interpolé
    b.set (0, ParamId::Fx1Type, 2.0f);       // reverb côté B
    CHECK (knobAt (0.25f) == 0.2f);
    CHECK (knobAt (0.75f) == 1.0f);
}

TEST_CASE ("Scene editing functions", "[core][session][scenes]")
{
    model::Project p;
    CHECK (sideScene (p, 0, 0, model::kSceneSideA) == 0);
    CHECK (sideScene (p, 0, 0, model::kSceneSideB) == model::kNumScenes / 2);
    CHECK_FALSE (assignScene (p, 0, 0, model::kSceneSideA, 0)); // déjà là
    CHECK (assignScene (p, 0, 0, model::kSceneSideA, 4));
    CHECK (sideScene (p, 0, 0, model::kSceneSideA) == 4);
    CHECK_FALSE (assignScene (p, 0, 0, 2, 4));
    CHECK_FALSE (assignScene (p, 0, 0, 0, model::kNumScenes));

    p.editPart (0, 0).track (2).setParam (ParamId::Pan, -0.5f);
    CHECK (sceneParamValue (p, 0, 0, 4, 2, ParamId::Pan) == -0.5f); // sans lock : la part
    CHECK_FALSE (sceneUsed (p, 0, 0, 4));
    CHECK (setSceneLock (p, 0, 0, 4, 2, ParamId::Pan, 0.5f));
    CHECK_FALSE (setSceneLock (p, 0, 0, 4, 2, ParamId::Pan, 0.5f));
    CHECK (isSceneLocked (p, 0, 0, 4, 2, ParamId::Pan));
    CHECK (sceneUsed (p, 0, 0, 4));
    CHECK (sceneParamValue (p, 0, 0, 4, 2, ParamId::Pan) == 0.5f);
    CHECK_FALSE (setSceneLock (p, 0, 9, 4, 2, ParamId::Pan, 0.5f));

    Clipboard clipboard;
    CHECK_FALSE (pasteScene (p, 0, 0, 7, clipboard));
    copyScene (p, 0, 0, 4, clipboard);
    CHECK (pasteScene (p, 0, 0, 7, clipboard));
    CHECK (isSceneLocked (p, 0, 0, 7, 2, ParamId::Pan));
    CHECK_FALSE (pasteScene (p, 0, 0, 7, clipboard));

    CHECK (clearSceneLock (p, 0, 0, 4, 2, ParamId::Pan));
    CHECK_FALSE (clearSceneLock (p, 0, 0, 4, 2, ParamId::Pan));
    CHECK (clearSceneTrack (p, 0, 0, 7, 2));
    CHECK_FALSE (clearScene (p, 0, 0, 7));
}

TEST_CASE ("Scenes follow the part and the crossfader is saved", "[core][serial][scenes]")
{
    const model::Project empty;
    model::Project p;
    setSceneLock (p, 1, 2, 3, 4, ParamId::FilterFreq, 500.0f);
    setSceneLock (p, 1, 2, 3, 0, ParamId::Pitch, 7.0f);
    assignScene (p, 1, 2, model::kSceneSideA, 3);
    assignScene (p, 0, 0, model::kSceneSideB, 15);

    // Les scènes appartiennent à la part : SAVE / RELOAD et copier / coller les prennent.
    CHECK (savePart (p, 1, 2));
    CHECK (clearSceneLock (p, 1, 2, 3, 0, ParamId::Pitch));
    CHECK (partModified (p, 1, 2));
    CHECK (reloadPart (p, 1, 2));
    CHECK (isSceneLocked (p, 1, 2, 3, 0, ParamId::Pitch));

    Clipboard clipboard;
    copyPart (p, 1, 2, clipboard);
    CHECK (pastePart (p, 5, 0, clipboard));
    CHECK (p.part (5, 0) == p.part (1, 2));

    p.setCrossfader (0.25f);
    p.sceneMute = { false, true };
    const auto loaded = model::loadProject (model::saveProject (p));
    REQUIRE (loaded.ok());
    CHECK (loaded.project == p);

    // Aux valeurs par défaut, rien n'est ajouté au fichier.
    model::Project same;
    same.setCrossfader (0.0f);
    CHECK (model::saveProject (same) == model::saveProject (empty));

    model::Project bounded;
    bounded.setCrossfader (3.0f);
    CHECK (bounded.crossfader == 1.0f);
}

TEST_CASE ("Crossfader settings are outside the undo history", "[core][model][scenes]")
{
    model::ProjectHistory history;
    CHECK (history.perform ("lock", [] (model::Project& p) { setSceneLock (p, 0, 0, 0, 0, ParamId::Pan, 1.0f); }));
    history.setCrossfader (0.75f);
    CHECK (history.setSceneMute (model::kSceneSideA, true));
    CHECK_FALSE (history.setSceneMute (model::kSceneSideA, true));
    CHECK_FALSE (history.setSceneMute (7, true));

    REQUIRE (history.undo());
    CHECK_FALSE (sceneUsed (history.current(), 0, 0, 0));
    CHECK (history.current().crossfader == 0.75f);
    CHECK (history.current().sceneMute[model::kSceneSideA]);
    REQUIRE (history.redo());
    CHECK (sceneUsed (history.current(), 0, 0, 0));
    CHECK (history.current().crossfader == 0.75f);
}
