#include <catch2/catch_test_macros.hpp>

#include <decatrack/core/fx/FxKnobs.h>
#include <decatrack/core/session/ControlMapping.h>
#include <decatrack/core/session/FxMapping.h>

using namespace decatrack;
using model::ParamId;
using namespace decatrack::session;

TEST_CASE ("FX1 list holds one treatment at a time", "[core][session][fx]")
{
    model::TrackSound sound;
    CHECK (fx1Choice (sound) == 0);

    chooseFx1 (sound, kFx1Filter);
    CHECK (fx1Choice (sound) == kFx1Filter);
    CHECK (sound.param (ParamId::FilterType) == 1.0f); // passe-bas
    CHECK (fx::fxTypeFromValue (sound.param (ParamId::Fx1Type)) == fx::FxType::Off); // aucun effet de slot

    chooseFx1 (sound, kFx1Eq);
    CHECK (fx1Choice (sound) == kFx1Eq); // meme a 0 dB
    CHECK (sound.param (ParamId::FilterType) == 0.0f);
    sound.setParam (ParamId::EqLowGain, 6.0f);

    chooseFx1 (sound, 1);
    CHECK (fx1Choice (sound) == 1);
    CHECK_FALSE (eqActive (sound));

    chooseFx1 (sound, 0);
    CHECK (fx1Choice (sound) == 0);
    CHECK (sound.param (ParamId::Fx1Type) == 0.0f);
}

TEST_CASE ("FX1 shows the filter or EQ of older projects", "[core][session][fx]")
{
    model::TrackSound sound;
    sound.setParam (ParamId::EqMidGain, -4.0f);
    CHECK (fx1Choice (sound) == kFx1Eq);

    sound.setParam (ParamId::FilterType, 3.0f);
    CHECK (fx1Choice (sound) == kFx1Filter);

    chooseFx1 (sound, kFx1Filter); // garde le type de filtre, coupe l'EQ
    CHECK (sound.param (ParamId::FilterType) == 3.0f);
    CHECK_FALSE (eqActive (sound));

    chooseFx1 (sound, 0); // OFF coupe aussi le filtre
    CHECK (sound.param (ParamId::FilterType) == 0.0f);

    CHECK (formatParam (ParamId::Fx1Type, static_cast<float> (kFx1Filter)) == "FILTER");
    CHECK (formatParam (ParamId::Fx1Type, static_cast<float> (kFx1Eq)) == "EQ");
    CHECK (formatParam (ParamId::Fx2Type, 8.0f) == "SPAT");
}

TEST_CASE ("Les listes FX suivent l'ordre de la machine, les absents grises", "[fx][session]")
{
    for (int slot = 0; slot < model::kNumFxSlots; ++slot)
    {
        const auto id = model::fxTypeParam (slot);
        std::string names;

        for (const auto& entry : fxList (slot))
            names += (entry.value < 0 ? "(" + std::string (entry.missing) + ")"
                                      : formatParam (id, static_cast<float> (entry.value))) + " ";

        CHECK (names == (slot == 0 ? "OFF FILTER EQ DJEQ PHS FLG CHO SPAT COMB CMP LOFI DLY REV (SPRING) (DARK) "
                                   : "OFF (FILTER) (EQ) DJEQ PHS FLG CHO SPAT COMB CMP LOFI DLY REV (SPRING) (DARK) "));

        for (int position = 0; position < fxChoiceCount (slot); ++position)
        {
            const auto value = static_cast<float> (fxChoiceAt (slot, position));
            CHECK (knobToParam (id, paramToKnob (id, value)) == value);
        }
    }
}
