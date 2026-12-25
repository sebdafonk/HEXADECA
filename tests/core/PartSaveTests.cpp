#include <catch2/catch_test_macros.hpp>

#include <decatrack/core/session/BankEditing.h>
#include <decatrack/core/session/PatternEditing.h>

// SAVE / RELOAD Part (module 2.12).
using namespace decatrack;
using namespace decatrack::session;

TEST_CASE ("Part save and reload", "[core][session][banks]")
{
    model::Project p;
    CHECK_FALSE (partSaved (p, 0, 0));
    CHECK_FALSE (reloadPart (p, 0, 0)); // jamais mémorisée

    p.editPart (0, 0).track (0).setParam (model::ParamId::Pitch, -6.0f);
    CHECK (savePart (p, 0, 0));
    CHECK_FALSE (savePart (p, 0, 0)); // déjà à jour
    CHECK_FALSE (partModified (p, 0, 0));

    p.editPart (0, 0).track (0).setParam (model::ParamId::Pitch, -20.0f);
    CHECK (partModified (p, 0, 0));
    CHECK (reloadPart (p, 0, 0));
    CHECK (p.part (0, 0).track (0).param (model::ParamId::Pitch) == -6.0f);
    CHECK (partSaved (p, 0, 0)); // la copie reste

    CHECK_FALSE (savePart (p, 99, 0));
    CHECK_FALSE (reloadPart (p, 0, 99));

    // Effacer la part ne touche pas à la copie.
    CHECK (clearPart (p, 0, 0));
    CHECK (reloadPart (p, 0, 0));
    CHECK (p.part (0, 0).track (0).param (model::ParamId::Pitch) == -6.0f);
}

TEST_CASE ("Saved part keeps its sample slot", "[core][session][banks]")
{
    model::Project p;
    const int first = assignFlexSample (p, {}, 0, "un.wav");
    REQUIRE (savePart (p, 0, 0));

    // Sans copie, le slot de la piste serait réutilisé pour le nouveau fichier.
    const int second = assignFlexSample (p, {}, 0, "deux.wav");
    CHECK (second != first);
    CHECK (p.flexSample (first) == "un.wav");

    REQUIRE (reloadPart (p, 0, 0));
    CHECK (p.part (0, 0).track (0).sampleSlot == first);
    CHECK (p.flexSample (first) == "un.wav");
}
