#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <decatrack/core/mod/TrackLfos.h>
#include <decatrack/core/model/ProjectSerializer.h>
#include <decatrack/core/render/SamplerProcessor.h>
#include <decatrack/core/session/ControlMapping.h>

#include <cstring>

using namespace decatrack;
using model::LfoField;
using model::ParamId;
using namespace decatrack::mod;

namespace
{
    const LfoDesign kDesign = TrackLfoParams::defaultDesign();

    LfoTime at (std::int64_t sample, double bpm = 120.0, double rate = 48000.0)
    {
        LfoTime t;
        t.sample = sample;
        t.bpm = bpm;
        t.sampleRate = rate;
        t.ppq = static_cast<double> (sample) * bpm / (60.0 * rate);
        return t;
    }

    LfoSettings settings (LfoWave wave, LfoTrigMode trig, double speed = 64.0, int mult = 3)
    {
        LfoSettings s;
        s.dest = LfoDest::Pitch;
        s.depth = 1.0;
        s.wave = wave;
        s.trig = trig;
        s.speed = speed;
        s.mult = mult;
        return s;
    }
}

TEST_CASE ("Lfo waves have the expected shapes", "[core][lfo]")
{
    CHECK (lfoWaveValue (LfoWave::Triangle, 0.0, 0, kDesign) == 0.0);
    CHECK (lfoWaveValue (LfoWave::Triangle, 0.25, 0, kDesign) == 1.0);
    CHECK (lfoWaveValue (LfoWave::Triangle, 0.75, 0, kDesign) == -1.0);
    CHECK (lfoWaveValue (LfoWave::Triangle, 1.0, 0, kDesign) == 0.0);
    CHECK (lfoWaveValue (LfoWave::Sine, 0.0, 0, kDesign) == 0.0);
    CHECK (lfoWaveValue (LfoWave::Sine, 0.25, 0, kDesign) == Catch::Approx (1.0));
    CHECK (lfoWaveValue (LfoWave::Sine, 0.125, 0, kDesign) == Catch::Approx (0.70710678));
    CHECK (lfoWaveValue (LfoWave::Sine, 0.75, 0, kDesign) == Catch::Approx (-1.0));
    CHECK (lfoWaveValue (LfoWave::Square, 0.2, 0, kDesign) == 1.0);
    CHECK (lfoWaveValue (LfoWave::Square, 0.7, 0, kDesign) == -1.0);
    CHECK (lfoWaveValue (LfoWave::Saw, 0.0, 0, kDesign) == -1.0);
    CHECK (lfoWaveValue (LfoWave::Saw, 1.0, 0, kDesign) == 1.0);
    CHECK (lfoWaveValue (LfoWave::Exp, 0.0, 0, kDesign) == Catch::Approx (1.0));
    CHECK (lfoWaveValue (LfoWave::Exp, 1.0, 0, kDesign) == Catch::Approx (0.0).margin (1e-12));
    CHECK (lfoWaveValue (LfoWave::Exp, 0.5, 0, kDesign) < 0.5); // courbe exponentielle
    CHECK (lfoWaveValue (LfoWave::Ramp, 0.25, 0, kDesign) == 0.75);
    CHECK (lfoWaveValue (LfoWave::Design, 0.0, 0, kDesign) == 0.0f);
    CHECK (lfoWaveValue (LfoWave::Design, 4.5 / 16.0, 0, kDesign) == 1.0f);
    CHECK (lfoWaveValue (LfoWave::Design, 1.0, 0, kDesign) == -0.25f); // dernière marche

    // RND : même clé, même valeur ; entre -1 et +1.
    for (std::uint64_t key = 0; key < 100; ++key)
    {
        const double v = lfoWaveValue (LfoWave::Random, 0.3, key, kDesign);
        CHECK (v >= -1.0);
        CHECK (v <= 1.0);
        CHECK (v == lfoWaveValue (LfoWave::Random, 0.9, key, kDesign));
    }
}

TEST_CASE ("Lfo speed follows the tempo or a fixed rate", "[core][lfo]")
{
    CHECK (lfoCyclesPerQuarter (16.0, 3) == 0.25); // un cycle par mesure
    CHECK (lfoCyclesPerQuarter (64.0, 0) == 0.125);
    CHECK (lfoCyclesPerQuarter (-16.0, 3) == -0.25);
    CHECK (lfoMultIsFixed (15));
    CHECK (lfoMultFactor (15) == 8);

    // FREE, calé sur le tempo : un cycle par noire (64 x8), à 120 BPM = 24000 échantillons.
    Lfo lfo;
    lfo.reset (1);
    lfo.set (settings (LfoWave::Triangle, LfoTrigMode::Free), at (0));
    CHECK (lfo.value (at (6000), kDesign) == Catch::Approx (1.0));
    CHECK (lfo.value (at (18000), kDesign) == Catch::Approx (-1.0));
    CHECK (lfo.value (at (12000, 60.0), kDesign) == Catch::Approx (1.0)); // 60 BPM : une noire = 48000 échantillons

    // Multiplicateur fixe (x8 fixe) : 64 x 8 / 512 x 2 noires/s = 2 Hz, quel que soit le tempo.
    lfo.set (settings (LfoWave::Triangle, LfoTrigMode::Free, 64.0, 15), at (0));
    CHECK (lfo.value (at (6000, 90.0), kDesign) == Catch::Approx (1.0));

    // Vitesse négative : forme parcourue à l'envers.
    lfo.set (settings (LfoWave::Triangle, LfoTrigMode::Free, -64.0), at (0));
    CHECK (lfo.value (at (6000), kDesign) == Catch::Approx (-1.0));

    // Phase de départ.
    auto shifted = settings (LfoWave::Triangle, LfoTrigMode::Free);
    shifted.phase = 0.25;
    lfo.set (shifted, at (0));
    CHECK (lfo.value (at (0), kDesign) == Catch::Approx (1.0));
}

TEST_CASE ("Lfo trig modes restart hold and stop", "[core][lfo]")
{
    Lfo lfo;
    lfo.reset (7);

    // TRIG : repart de la phase de départ au trig.
    lfo.set (settings (LfoWave::Triangle, LfoTrigMode::Trig), at (0));
    lfo.trigger (at (10000), 1, kDesign);
    CHECK (lfo.value (at (10000), kDesign) == 0.0);
    CHECK (lfo.value (at (16000), kDesign) == Catch::Approx (1.0));

    // ONE : un cycle puis la fin du cycle (RAMP : 0, SAW : +1).
    lfo.set (settings (LfoWave::Ramp, LfoTrigMode::One), at (0));
    lfo.trigger (at (1000), 2, kDesign);
    CHECK (lfo.value (at (1000), kDesign) == 1.0);
    CHECK (lfo.value (at (13000), kDesign) == Catch::Approx (0.5));
    CHECK (lfo.value (at (1000 + 24000), kDesign) == 0.0);
    CHECK (lfo.value (at (1000 + 90000), kDesign) == 0.0);

    lfo.set (settings (LfoWave::Saw, LfoTrigMode::One), at (0));
    lfo.trigger (at (0), 3, kDesign);
    CHECK (lfo.value (at (50000), kDesign) == 1.0);

    // HALF : un demi-cycle (SAW : 0 à la fin).
    lfo.set (settings (LfoWave::Saw, LfoTrigMode::Half), at (0));
    lfo.trigger (at (0), 4, kDesign);
    CHECK (lfo.value (at (50000), kDesign) == 0.0);

    // HOLD : valeur libre prise au trig, tenue.
    lfo.set (settings (LfoWave::Triangle, LfoTrigMode::Hold), at (0));
    lfo.trigger (at (6000), 5, kDesign);
    CHECK (lfo.value (at (6000), kDesign) == Catch::Approx (1.0));
    CHECK (lfo.value (at (18000), kDesign) == Catch::Approx (1.0));
}

TEST_CASE ("Lfo phase stays continuous when speed or tempo change", "[core][lfo]")
{
    Lfo lfo;
    lfo.reset (1);
    lfo.set (settings (LfoWave::Saw, LfoTrigMode::Trig), at (0));
    lfo.trigger (at (0), 1, kDesign);
    const double before = lfo.value (at (6000), kDesign); // 1/4 de cycle : -0.5
    CHECK (before == Catch::Approx (-0.5));

    // Vitesse doublée à 6000 : même valeur à cet instant, puis deux fois plus vite.
    lfo.set (settings (LfoWave::Saw, LfoTrigMode::Trig, 128.0), at (6000));
    CHECK (lfo.value (at (6000), kDesign) == Catch::Approx (before));
    CHECK (lfo.value (at (9000), kDesign) == Catch::Approx (0.0));

    // Tempo divisé par deux à 9000 (retime) : continu, puis deux fois plus lent.
    lfo.retime (at (9000, 60.0));
    CHECK (lfo.value (at (9000, 60.0), kDesign) == Catch::Approx (0.0));
    CHECK (lfo.value (at (12000, 60.0), kDesign) == Catch::Approx (0.25));
}

TEST_CASE ("Track lfos add depth times span per destination", "[core][lfo]")
{
    TrackLfoParams params;
    params.lfos[0] = settings (LfoWave::Square, LfoTrigMode::Trig);
    params.lfos[0].depth = 0.5;
    params.lfos[1] = settings (LfoWave::Square, LfoTrigMode::Trig);
    params.lfos[1].depth = 0.25;
    params.lfos[2] = settings (LfoWave::Square, LfoTrigMode::Trig);
    params.lfos[2].dest = LfoDest::Volume;
    params.lfos[2].depth = -1.0;

    TrackLfos lfos;
    lfos.reset (0);
    CHECK_FALSE (lfos.isActive());
    lfos.set (params, at (0));
    lfos.trigger (at (0), 1);
    CHECK (lfos.isActive());

    const auto offsets = lfos.offsets (at (100));
    CHECK (offset (offsets, LfoDest::Pitch) == Catch::Approx (0.75 * 24.0));
    CHECK (offset (offsets, LfoDest::Volume) == Catch::Approx (-0.5));
    CHECK (offset (offsets, LfoDest::Pan) == 0.0);
    CHECK (offset (offsets, LfoDest::Off) == 0.0);

    params.lfos[0].depth = 0.0; // profondeur nulle : inactif
    params.lfos[1].dest = LfoDest::Off;
    params.lfos[2].depth = 0.0;
    lfos.set (params, at (200));
    CHECK_FALSE (lfos.isActive());
}

TEST_CASE ("Lfo parameters come from the part and the locks", "[core][lfo][render]")
{
    model::TrackSound sound;
    CHECK (render::SamplerProcessor::lfoParams (sound, model::Step {}) == TrackLfoParams {});

    sound.setParam (model::lfoParam (1, LfoField::Dest), 4.0f);
    sound.setParam (model::lfoParam (1, LfoField::Wave), 1.0f);
    sound.setParam (model::lfoParam (1, LfoField::Depth), 0.5f);
    sound.setParam (model::lfoParam (1, LfoField::Mult), 14.0f);
    sound.setParam (model::lfoParam (1, LfoField::Trig), 3.0f);
    sound.setParam (model::lfoDesignParam (3), -0.4f);

    model::Step step;
    step.setLock (model::lfoParam (1, LfoField::Speed), -8.0f);
    step.setLock (model::lfoParam (2, LfoField::Phase), 0.5f);

    const auto p = render::SamplerProcessor::lfoParams (sound, step);
    CHECK (p.lfos[1].dest == LfoDest::FilterFreq);
    CHECK (p.lfos[1].wave == LfoWave::Sine);
    CHECK (p.lfos[1].depth == 0.5);
    CHECK (p.lfos[1].mult == 14);
    CHECK (p.lfos[1].trig == LfoTrigMode::One);
    CHECK (p.lfos[1].speed == -8.0);
    CHECK (p.lfos[2].phase == 0.5);
    CHECK (p.design[3] == -0.4f);
    CHECK (p.lfos[0] == LfoSettings {});

    // Trig Lock : seulement les locks de LFO.
    CHECK_FALSE (render::SamplerProcessor::lockTrigLfoParams (p, model::Step {}).has_value());
    model::Step lockStep;
    lockStep.setLock (ParamId::Pitch, 3.0f);
    CHECK_FALSE (render::SamplerProcessor::lockTrigLfoParams (p, lockStep).has_value());
    lockStep.setLock (model::lfoParam (0, LfoField::Depth), -1.0f);
    lockStep.setLock (model::lfoDesignParam (15), 1.0f);
    const auto locked = render::SamplerProcessor::lockTrigLfoParams (p, lockStep);
    REQUIRE (locked.has_value());
    CHECK (locked->lfos[0].depth == -1.0);
    CHECK (locked->design[15] == 1.0f);
    CHECK (locked->lfos[1] == p.lfos[1]);
}

TEST_CASE ("Lfo pages map the encoders", "[core][lfo][session]")
{
    using namespace decatrack::session;

    CHECK (pageParam (kLfoPage, 0) == ParamId::Lfo1Speed);
    CHECK (pageParam (kLfoPage, 2) == ParamId::Lfo3Speed);
    CHECK (pageParam (kLfoPage, 3) == ParamId::Lfo1Depth);
    CHECK (pageParam (kLfo1Page, 0) == ParamId::Lfo1Dest);
    CHECK (pageParam (kLfo1Page + 1, 1) == ParamId::Lfo2Wave);
    CHECK (pageParam (kLfo1Page + 2, 4) == ParamId::Lfo3Phase);
    CHECK_FALSE (pageParam (kLfo1Page, 5).has_value());
    CHECK_FALSE (pageParam (kLfoDesignPage, 0).has_value());
    CHECK (std::strcmp (pageParamName (kLfo1Page + 1, 2), "MUL2") == 0);

    CHECK (funcPage (kLfoPage, kLfoPage) == kLfo1Page);
    CHECK (funcPage (kLfo1Page, kLfoPage) == kLfo1Page + 1);
    CHECK (funcPage (kLfo1Page + 2, kLfoPage) == kLfoDesignPage);
    CHECK (funcPage (kLfoDesignPage, kLfoPage) == kLfoPage);
    CHECK (funcPage (kSrcPage, kLfoPage) == kLfo1Page);
    CHECK (pageKey (kLfoDesignPage) == kLfoPage);
    CHECK (pageKey (kLfo1Page + 1) == kLfoPage);
    CHECK (std::strcmp (pageTitle (kLfo1Page + 2), "LFO3") == 0);
    CHECK (std::strcmp (pageTitle (kLfoDesignPage), "DESIGN") == 0);

    CHECK (formatParam (ParamId::Lfo1Mult, 3.0f) == "BPM x8");
    CHECK (formatParam (ParamId::Lfo1Mult, 23.0f) == "FIX x2048");
    CHECK (formatParam (ParamId::Lfo2Dest, 4.0f) == "FREQ");
    CHECK (formatParam (ParamId::Lfo2Wave, 7.0f) == "DSGN");
    CHECK (formatParam (ParamId::Lfo3Trig, 3.0f) == "ONE");
    CHECK (formatParam (ParamId::Lfo1Depth, 0.125f) == "+12.5%");
    CHECK (formatParam (ParamId::Lfo1Depth, 0.0f) == "0%");
    CHECK (formatParam (ParamId::Lfo1Phase, 0.25f) == "90deg");
    CHECK (formatParam (ParamId::Lfo1Speed, -8.0f) == "-8");
    CHECK (formatParam (ParamId::LfoDesign2, 0.25f) == "+0.25");

    CHECK (knobToParam (ParamId::Lfo1Mult, 0.5f) == 12.0f); // entier
    CHECK (knobToParam (ParamId::Lfo1Speed, 0.5f) == 0.0f);
    CHECK (knobToParam (ParamId::Lfo1Depth, 0.5f) == 0.0f);
    CHECK (knobToParam (ParamId::Lfo1Phase, 0.25f) == Catch::Approx (0.25f));
}

TEST_CASE ("Lfo parameters survive save and load", "[core][lfo][format]")
{
    model::Project project;
    auto& sound = project.editPart (0, 0).track (4);
    sound.setParam (model::lfoParam (2, LfoField::Dest), 7.0f);
    sound.setParam (model::lfoParam (2, LfoField::Depth), -0.3f);
    sound.setParam (model::lfoDesignParam (9), 0.6f);
    project.editPattern (0, 0).step (4, 2).trig = model::TrigType::Lock;
    project.editPattern (0, 0).step (4, 2).setLock (model::lfoParam (0, LfoField::Speed), 32.0f);

    const auto loaded = model::loadProject (model::saveProject (project));
    REQUIRE (loaded.ok());
    CHECK (loaded.project == project);
}
