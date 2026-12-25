#include <catch2/catch_test_macros.hpp>

#include <decatrack/core/model/ProjectSerializer.h>
#include <decatrack/core/seq/ConditionState.h>
#include <decatrack/core/serial/ByteStream.h>
#include <decatrack/core/session/LockEditing.h>
#include <decatrack/core/session/TrigEditing.h>

#include <set>
#include <string>

using namespace decatrack;
using model::ConditionType;
using model::TrigCondition;
using serial::ByteWriter;
using serial::makeTag;

namespace
{
    TrigCondition cond (ConditionType type, int a = 0, int b = 0)
    {
        return model::makeCondition (static_cast<int> (type), a, b);
    }

    std::string name (TrigCondition c)
    {
        char buffer[16] {};
        return model::conditionName (c, buffer, static_cast<int> (sizeof (buffer)));
    }
}

TEST_CASE ("Trig condition choices list every condition once", "[core][model][cond]")
{
    CHECK (model::numConditionChoices() == 9 + 19 + 35);
    CHECK (model::conditionChoice (0).isNone());

    std::set<std::string> names;

    for (int i = 0; i < model::numConditionChoices(); ++i)
    {
        const auto c = model::conditionChoice (i);
        CHECK (model::conditionChoiceIndex (c) == i);
        CHECK (model::makeCondition (static_cast<int> (c.type), c.a, c.b) == c); // normalisée
        names.insert (name (c));
    }

    CHECK (static_cast<int> (names.size()) == model::numConditionChoices());
    CHECK (name (cond (ConditionType::NotFill)) == "!FILL");
    CHECK (name (cond (ConditionType::Probability, 25)) == "25%");
    CHECK (name (cond (ConditionType::Ratio, 3, 8)) == "3:8");
    CHECK (name (model::conditionChoice (9 + 19)) == "1:2");
    CHECK (name (model::conditionChoice (999)) == "8:8");

    // Valeurs invalides : aucune condition.
    CHECK (cond (ConditionType::Probability, 0).isNone());
    CHECK (cond (ConditionType::Probability, 100).isNone());
    CHECK (cond (ConditionType::Ratio, 3, 2).isNone());
    CHECK (cond (ConditionType::Ratio, 1, 9).isNone());
    CHECK (model::makeCondition (model::kNumConditionTypes).isNone());
    CHECK (cond (ConditionType::Fill, 4, 5) == cond (ConditionType::Fill)); // a, b remis à 0
}

TEST_CASE ("Condition state evaluates fill, PRE, NEI and 1ST", "[core][seq][cond]")
{
    seq::ConditionState state;
    const auto eval = [&] (TrigCondition c, int track, std::int64_t tick = 0, int length = 16, std::int64_t start = 0)
    {
        return state.evaluate (c, track, tick, length, start);
    };

    CHECK (eval ({}, 0));
    CHECK_FALSE (eval (cond (ConditionType::Fill), 0));
    CHECK (eval (cond (ConditionType::NotFill), 0));
    state.setFill (true);
    CHECK (eval (cond (ConditionType::Fill), 0));
    CHECK_FALSE (eval (cond (ConditionType::NotFill), 0));

    // PRE : dernière condition évaluée sur la piste (ici !FILL, faux). « Aucune » ne compte pas.
    CHECK_FALSE (eval (cond (ConditionType::Pre), 0));
    CHECK (eval (cond (ConditionType::NotPre), 0));
    CHECK (eval ({}, 0));
    CHECK_FALSE (eval (cond (ConditionType::Pre), 0)); // PRE ne s'écrit pas lui-même

    // NEI : piste précédente ; T1 n'a pas de voisine.
    CHECK (eval (cond (ConditionType::Fill), 3));
    CHECK (eval (cond (ConditionType::Neighbor), 4));
    CHECK_FALSE (eval (cond (ConditionType::NotNeighbor), 4));
    CHECK_FALSE (eval (cond (ConditionType::Neighbor), 0));
    CHECK (eval (cond (ConditionType::NotNeighbor), 0));

    // 1ST : premier tour de la piste depuis le tick de départ.
    CHECK (eval (cond (ConditionType::First), 1, 15, 16, 0));
    CHECK_FALSE (eval (cond (ConditionType::First), 1, 16, 16, 0));
    CHECK (eval (cond (ConditionType::First), 1, 20, 16, 18)); // départ au milieu du 2e tour
    CHECK (eval (cond (ConditionType::NotFirst), 1, 32, 16, 18));

    state.reset();
    CHECK_FALSE (eval (cond (ConditionType::Pre), 3)); // mémoire effacée
    CHECK (state.fillActive());                         // le mode Fill reste
}

TEST_CASE ("Probability draws are deterministic and close to the percentage", "[core][seq][cond]")
{
    for (const int percent : { 1, 25, 50, 90, 99 })
    {
        int hits = 0;
        constexpr int kDraws = 20000;

        for (int tick = 0; tick < kDraws; ++tick)
            hits += seq::ConditionState::randomPercent (tick % kNumTracks, tick) < percent ? 1 : 0;

        CHECK (hits > kDraws * (percent - 2) / 100);
        CHECK (hits < kDraws * (percent + 2) / 100);
    }

    CHECK (seq::ConditionState::randomPercent (3, 12345) == seq::ConditionState::randomPercent (3, 12345));
    CHECK (seq::ConditionState::iteration (-1, 16) == -1);
    CHECK (seq::ConditionState::iteration (31, 16) == 1);
}

TEST_CASE ("Conditions and micro timing survive save and load", "[core][model][serial][cond]")
{
    model::Project project;
    auto& pattern = project.editPattern (2, 3);
    pattern.step (1, 4).trig = model::TrigType::Sample;
    pattern.step (1, 4).condition = cond (ConditionType::Ratio, 2, 5);
    pattern.step (1, 4).setMicroTiming (-7);
    pattern.step (9, 63).trig = model::TrigType::Lock;
    pattern.step (9, 63).condition = cond (ConditionType::Probability, 33);

    const auto loaded = model::loadProject (model::saveProject (project));
    REQUIRE (loaded.ok());
    CHECK (loaded.project == project);

    // Un pas sans condition ni micro-timing n'écrit rien de plus qu'avant le module 2.2.
    CHECK (model::saveProject (model::Project {}) == model::saveProject (model::Project {}));
    CHECK (model::Step {}.isDefault());
    model::Step micro;
    micro.setMicroTiming (99);
    CHECK (micro.microTiming == model::kMaxMicroTiming);
    CHECK_FALSE (micro.isDefault());
}

TEST_CASE ("Invalid condition chunks are ignored and micro timing is clamped", "[core][model][serial][cond]")
{
    std::vector<std::uint8_t> bytes;
    ByteWriter w (bytes);
    w.u32 (makeTag ('D', 'T', 'P', 'J'));
    w.u32 (model::kProjectFormatVersion);

    const auto bank = w.beginChunk (makeTag ('B', 'A', 'N', 'K'));
    w.u8 (0);
    const auto pattern = w.beginChunk (makeTag ('P', 'A', 'T', 'N'));
    w.u8 (0);
    const auto track = w.beginChunk (makeTag ('P', 'T', 'R', 'K'));
    w.u8 (0);

    const auto writeStep = [&] (int index, std::uint8_t type, std::uint8_t a, std::uint8_t b, std::int32_t micro)
    {
        const auto step = w.beginChunk (makeTag ('S', 'T', 'E', 'P'));
        w.u8 (static_cast<std::uint8_t> (index));
        const auto trig = w.beginChunk (makeTag ('T', 'R', 'I', 'G'));
        w.u8 (static_cast<std::uint8_t> (model::TrigType::Sample));
        w.endChunk (trig);
        const auto c = w.beginChunk (makeTag ('C', 'O', 'N', 'D'));
        w.u8 (type);
        w.u8 (a);
        w.u8 (b);
        w.endChunk (c);
        const auto m = w.beginChunk (makeTag ('U', 'T', 'I', 'M'));
        w.i32 (micro);
        w.endChunk (m);
        w.endChunk (step);
    };

    writeStep (0, 200, 0, 0, -1000); // type inconnu
    writeStep (1, static_cast<std::uint8_t> (ConditionType::Ratio), 5, 3, 1000); // a > b
    writeStep (2, static_cast<std::uint8_t> (ConditionType::Ratio), 3, 4, 5);

    w.endChunk (track);
    w.endChunk (pattern);
    w.endChunk (bank);

    const auto loaded = model::loadProject (bytes);
    REQUIRE (loaded.ok());
    const auto& p = loaded.project.pattern (0, 0);
    CHECK (p.step (0, 0).condition.isNone());
    CHECK (p.step (0, 0).microTiming == model::kMinMicroTiming);
    CHECK (p.step (0, 1).condition.isNone());
    CHECK (p.step (0, 1).microTiming == model::kMaxMicroTiming);
    CHECK (p.step (0, 2).condition == cond (ConditionType::Ratio, 3, 4));
    CHECK (p.step (0, 2).microTiming == 5);
}

TEST_CASE ("Trig editing sets conditions and micro timing only on trigs", "[core][session][cond]")
{
    model::Project project;
    const session::PatternRef ref;
    const auto step = [&] { return project.pattern (0, 0).step (3, 6); };

    CHECK_FALSE (session::setStepCondition (project, ref, 3, 6, cond (ConditionType::Fill)));
    CHECK_FALSE (session::setStepMicroTiming (project, ref, 3, 6, 4));
    CHECK (step().isDefault());

    session::toggleTrig (project, ref, 3, 6);
    CHECK (session::setStepCondition (project, ref, 3, 6, cond (ConditionType::Fill)));
    CHECK_FALSE (session::setStepCondition (project, ref, 3, 6, cond (ConditionType::Fill))); // inchangé
    CHECK (session::setStepMicroTiming (project, ref, 3, 6, -40));
    CHECK (session::stepMicroTiming (project, ref, 3, 6) == model::kMinMicroTiming);
    CHECK (session::stepCondition (project, ref, 3, 6) == cond (ConditionType::Fill));

    session::toggleTrig (project, ref, 3, 6); // trig effacé : condition et micro-timing aussi
    CHECK (step().isDefault());

    // Un trig Lock qui perd son dernier lock perd aussi condition et micro-timing.
    session::setStepLock (project, ref, 3, 6, model::ParamId::Volume, 0.5f);
    session::setStepCondition (project, ref, 3, 6, cond (ConditionType::Ratio, 1, 2));
    session::setStepMicroTiming (project, ref, 3, 6, 3);
    session::clearStepLocks (project, ref, 3, 6);
    CHECK (step().isDefault());

    // Liste de l'UI : bornée aux deux bouts.
    CHECK (session::stepConditionChoice ({}, -1).isNone());
    CHECK (session::stepConditionChoice ({}, 1) == cond (ConditionType::Fill));
    CHECK (session::stepConditionChoice (model::conditionChoice (model::numConditionChoices() - 1), 1)
           == cond (ConditionType::Ratio, 8, 8));
    CHECK (session::formatCondition (cond (ConditionType::Ratio, 1, 2)) == "COND 1:2");
    CHECK (session::formatMicroTiming (3) == "UTIME +3/24");
    CHECK (session::formatMicroTiming (-23) == "UTIME -23/24");
    CHECK (session::formatMicroTiming (0) == "UTIME 0");
}
