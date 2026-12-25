#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <decatrack/core/session/ControlMapping.h>
#include <decatrack/core/session/KnobText.h>

using namespace decatrack;
using Catch::Approx;
using model::ParamId;

namespace
{
    // Valeur obtenue en tapant le texte pour ce réglage.
    std::optional<float> typed (ParamId id, const char* text)
    {
        const auto position = session::knobFromText (
            [id] (float p) { return session::formatParam (id, session::knobToParam (id, p)); }, text);

        return position ? std::optional<float> (session::knobToParam (id, *position)) : std::nullopt;
    }
}

TEST_CASE ("Typed values accept the units shown on screen")
{
    CHECK (*typed (ParamId::Volume, "0.5") == Approx (0.5f).margin (0.006));
    CHECK (*typed (ParamId::Volume, "0,25") == Approx (0.25f).margin (0.006));
    CHECK (*typed (ParamId::Attack, "120ms") == Approx (120.0f).margin (1.0));
    CHECK (*typed (ParamId::Release, "1.5 s") == Approx (1500.0f).margin (10.0));
    CHECK (*typed (ParamId::FilterFreq, "1.2k") == Approx (1200.0f).margin (6.0));
    CHECK (*typed (ParamId::FilterFreq, "440") == Approx (440.0f).margin (1.0));
    CHECK (*typed (ParamId::Pitch, "-7") == -7.0f);
    CHECK (*typed (ParamId::Pitch, "+12") == 12.0f);
    CHECK (*typed (ParamId::EqLowGain, "-3.5") == Approx (-3.5f));
}

TEST_CASE ("Typed values accept names and pan sides")
{
    CHECK (*typed (ParamId::Pan, "L50") == Approx (-0.5f).margin (0.006));
    CHECK (*typed (ParamId::Pan, "-50") == Approx (-0.5f).margin (0.006));
    CHECK (*typed (ParamId::Pan, "c") == Approx (0.0f).margin (0.006));
    CHECK (*typed (ParamId::FilterType, "hp") == 3.0f);
    CHECK (*typed (ParamId::Loop, "on") == 1.0f);
}

TEST_CASE ("Typed values are clamped and unrelated text is refused")
{
    CHECK (*typed (ParamId::Volume, "9") == 1.0f);
    CHECK (*typed (ParamId::Pitch, "-99") == -24.0f);
    CHECK_FALSE (typed (ParamId::Volume, "abc"));
    CHECK_FALSE (typed (ParamId::Volume, ""));
    CHECK_FALSE (typed (ParamId::FilterType, "xyz"));
}
