#include <catch2/catch_test_macros.hpp>

#include "FxTestSupport.h"
#include "SamplerTestSupport.h"
#include "VoiceTestSupport.h"

#include <decatrack/core/fx/TrackFx.h>
#include <decatrack/core/session/FxMapping.h>

#include <algorithm>
#include <cmath>

using namespace decatrack;
using namespace decatrack::test::fxslot;
using model::ParamId;

namespace
{
    constexpr int kFrames = 8000;  // bruit avant le freeze
    constexpr int kAfter = 12000;  // silence pendant, puis après
    constexpr int kRamp = 96;      // 2 ms

    // Temps libre (~45 ms), sans réinjection, filtre ouvert, dosage nul (comme un répéteur importé).
    const fx::FxKnobValues kRepeater { 0.5, 0.0, 1.0, 0.0, 0.0, 0.0 };

    struct Frozen
    {
        Stereo dry, frozen, released;
        int period = 0;
    };

    Frozen run (const std::vector<int>& blocks)
    {
        auto slot = makeSlot (FxType::Delay);
        slot->set ({ FxType::Delay, kRepeater });

        const Stereo silence { std::vector<float> (kAfter), std::vector<float> (kAfter) };

        Frozen r;
        r.dry = runSlot (*slot, noiseBurst (kFrames, kFrames), blocks);
        r.period = static_cast<int> (std::floor (slot->getDelay().targetDelay() + 0.5));
        slot->setFreeze (true);
        r.frozen = runSlot (*slot, silence, blocks);
        slot->setFreeze (false);
        r.released = runSlot (*slot, silence, blocks);
        return r;
    }
}

TEST_CASE ("Freeze loops the last period of the delay without loss", "[core][fx2][freeze]")
{
    const auto r = run ({ 512 });
    REQUIRE (r.period > 4 * kRamp);
    REQUIRE (r.period < kAfter / 3);

    // Dosage nul : avant le freeze, le son sec seul, bit à bit.
    CHECK (r.dry.left == noiseBurst (kFrames, kFrames).left);

    // Gelé : une boucle qui se répète à l'identique, alors que l'entrée est muette.
    double energy = 0.0;
    int differences = 0;

    for (int i = kRamp; i + r.period < kAfter; ++i)
    {
        const auto a = static_cast<std::size_t> (i), b = static_cast<std::size_t> (i + r.period);
        differences += r.frozen.left[a] == r.frozen.left[b] && r.frozen.right[a] == r.frozen.right[b] ? 0 : 1;
        energy += static_cast<double> (r.frozen.left[a]) * r.frozen.left[a];
    }

    CHECK (differences == 0);
    CHECK (energy > 1.0);

    // Relâché : retour au son sec (muet) après le fondu.
    for (int i = kRamp; i < kAfter; ++i)
        REQUIRE (r.released.left[static_cast<std::size_t> (i)] == 0.0f);
}

TEST_CASE ("Freeze loop length can change without losing the sound", "[core][fx2][freeze]")
{
    constexpr int kEighth = 12000; // 48 kHz, 120 BPM
    constexpr int kBlock = 3 * kEighth;
    auto slot = makeSlot (FxType::Delay);
    slot->set ({ FxType::Delay, kRepeater });
    runSlot (*slot, noiseBurst (kBlock, kBlock), { 512 });

    const Stereo silence { std::vector<float> (kBlock), std::vector<float> (kBlock) };
    slot->setFreeze (true, 0.5); // une croche
    const auto first = runSlot (*slot, silence, { 512 });
    slot->setFreeze (true, 0.125); // puis une triple croche
    const auto shorter = runSlot (*slot, silence, { 512 });
    slot->setFreeze (true, 0.5);
    const auto again = runSlot (*slot, silence, { 512 });

    int differences = 0;

    for (int i = kRamp; i + kEighth < kBlock; ++i)
        differences += first.left[static_cast<std::size_t> (i)] == first.left[static_cast<std::size_t> (i + kEighth)] ? 0 : 1;

    for (int i = 0; i + kEighth / 4 < kBlock; ++i)
        differences += shorter.left[static_cast<std::size_t> (i)]
                           == shorter.left[static_cast<std::size_t> (i + kEighth / 4)] ? 0 : 1;

    CHECK (differences == 0);
    // La longueur initiale retrouve le même son : rien n'a été écrasé.
    CHECK (std::equal (again.left.begin() + kEighth, again.left.begin() + 2 * kEighth,
                       first.left.begin() + kEighth));
}

TEST_CASE ("Freeze does not depend on the block size", "[core][fx2][freeze]")
{
    const auto a = run ({ 512 });
    const auto b = run ({ 1, 7, 333, 64 });
    CHECK (a.frozen.left == b.frozen.left);
    CHECK (a.released.right == b.released.right);
}

TEST_CASE ("Freeze is held by the key or wanted by the note", "[core][fx2][freeze]")
{
    fx::TrackFx track;
    track.prepare (48000.0);
    CHECK_FALSE (track.isFrozen());

    auto params = track.params();
    params.freeze = true;
    track.set (params, false);
    CHECK (track.isFrozen());
    track.releaseFreeze(); // arrêt du transport
    CHECK_FALSE (track.isFrozen());

    track.holdFreeze (true);
    params.freeze = false;
    track.set (params, false); // un trig sans lock ne lâche pas la touche tenue
    track.releaseFreeze();
    CHECK (track.isFrozen());
    track.holdFreeze (false);
    CHECK_FALSE (track.isFrozen());
}

TEST_CASE ("A freeze lock holds until the next note", "[core][fx2][freeze][render]")
{
    model::Project project;
    auto& sound = project.editPart (0, 0).track (0);
    sound.machine = model::MachineType::Flex;
    sound.sampleSlot = 0;
    session::setFxType (sound, 0, static_cast<float> (static_cast<int> (FxType::Delay)));

    auto& pattern = project.editPattern (0, 0);
    pattern.step (0, 0).trig = model::TrigType::Sample;
    pattern.step (0, 4).trig = model::TrigType::Lock;
    pattern.step (0, 4).setLock (ParamId::Freeze, 1.0f);
    pattern.step (0, 8).trig = model::TrigType::Sample;

    test::VoiceSampleFixture fixture ("freeze_lock", test::makeRamp (1, 48000), 48000);

    bool early = true, during = false, after = true;
    test::renderSamplerProject (project, fixture, { 512 }, 1.5,
                                [&] (const render::SamplerProcessor& sampler, std::int64_t at)
    {
        const bool frozen = sampler.trackFx (0).isFrozen();

        if (at == 512 * 20)  early = frozen;  // pas 2
        if (at == 512 * 60)  during = frozen; // pas 6
        if (at == 512 * 100) after = frozen;  // pas 9
    });

    CHECK_FALSE (early);
    CHECK (during);
    CHECK_FALSE (after);
}
