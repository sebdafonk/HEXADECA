#include <catch2/catch_test_macros.hpp>

#include "AllocationTracker.h"
#include "VoiceTestSupport.h"

#include <decatrack/core/render/SamplerProcessor.h>

#include <cmath>
#include <memory>
#include <vector>

using namespace decatrack;
using namespace decatrack::test;

// Pads VELOCITIES et RETRIGS (SamplerProcessor::playNote) et boucle des pads FREEZE (setFreeze).
namespace
{
    constexpr int kTotal = 24576; // 48 kHz, 120 BPM : 1/16 de ronde = 6000 échantillons

    model::Project makeProject()
    {
        model::Project project;
        auto& part = project.editPart (0, project.pattern (0, 0).partIndex);
        part.track (0).machine = model::MachineType::Flex;
        part.track (0).sampleSlot = 0;
        return project;
    }

    // Joue un pad au départ, le relâche à releaseAt (-1 : jamais) ; canal gauche du mix.
    std::vector<float> renderPad (VoiceSampleFixture& fixture, int block, int velocity, int retrig, int releaseAt = -1)
    {
        rt::SnapshotExchange<model::Project> projects;
        render::SamplerProcessor sampler (projects, fixture.manager);
        projects.publish (std::make_unique<model::Project> (makeProject()));

        Transport transport;
        transport.prepare (48000.0);
        transport.setInternalTempo (120.0);
        sampler.prepare (48000.0, block, 2);
        sampler.playNote (0, 0, 0, 0, std::nullopt, velocity, retrig);

        std::vector<float> l (static_cast<std::size_t> (block)), r (l), out;

        while (static_cast<int> (out.size()) < kTotal)
        {
            if (releaseAt >= 0 && static_cast<int> (out.size()) == releaseAt)
                sampler.releaseNote (0);

            fixture.service();
            std::fill (l.begin(), l.end(), 0.0f);
            std::fill (r.begin(), r.end(), 0.0f);
            float* channels[] = { l.data(), r.data() };
            transport.beginBlock (nullptr, block);
            sampler.process (transport, { channels, 2, block });
            out.insert (out.end(), l.begin(), l.end());
        }

        out.resize (kTotal);
        return out;
    }

    float peak (const std::vector<float>& audio, int from, int to)
    {
        float result = 0.0f;

        for (int i = from; i < to; ++i)
            result = std::max (result, std::abs (audio[static_cast<std::size_t> (i)]));

        return result;
    }
}

TEST_CASE ("A pad velocity sets the volume of the note", "[core][play][render]")
{
    VoiceSampleFixture fixture ("pad_velocity", makeRamp (2, 48000), 48000);
    const auto full = renderPad (fixture, 512, 127, 0);
    const auto half = renderPad (fixture, 512, 64, 0);
    CHECK (peak (half, 0, kTotal) > 0.0f);
    CHECK (peak (half, 0, kTotal) < 0.75f * peak (full, 0, kTotal));
}

TEST_CASE ("A held retrig pad restarts the note on the sample until released", "[core][play][render]")
{
    VoiceSampleFixture fixture ("pad_retrig", makeRamp (2, 48000), 48000);
    const auto held = renderPad (fixture, 512, 0, 16);

    // La rampe repart à zéro à chaque reprise : après le fondu, les mêmes échantillons qu'au départ.
    for (int i = 500; i < 5000; i += 500)
    {
        CHECK (std::abs (held[static_cast<std::size_t> (6000 + i)] - held[static_cast<std::size_t> (i)]) < 1.0e-4f);
        CHECK (std::abs (held[static_cast<std::size_t> (18000 + i)] - held[static_cast<std::size_t> (i)]) < 1.0e-4f);
    }

    CHECK (renderPad (fixture, 64, 0, 16) == held); // indépendant de la taille des blocs

    const auto released = renderPad (fixture, 512, 0, 16, 2048);
    CHECK (std::abs (released[6500] - held[6500]) > 1.0e-3f); // plus de reprise après le relâchement
}

TEST_CASE ("Retrig and freeze repeats allocate nothing", "[core][play][rt]")
{
    VoiceSampleFixture fixture ("pad_rt", makeRamp (2, 48000), 48000);
    rt::SnapshotExchange<model::Project> projects;
    render::SamplerProcessor sampler (projects, fixture.manager);
    projects.publish (std::make_unique<model::Project> (makeProject()));

    Transport transport;
    transport.prepare (48000.0);
    sampler.prepare (48000.0, 512, 2);
    std::vector<float> l (512, 0.0f), r (512, 0.0f);
    float* channels[] = { l.data(), r.data() };
    fixture.service();

    const ScopedAllocationCounter counter;
    sampler.playNote (0, 0, 0, 0, std::nullopt, 100, 80);
    sampler.setFreeze (1u, 0, 12);

    for (int i = 0; i < 16; ++i)
    {
        transport.beginBlock (nullptr, 512);
        sampler.process (transport, { channels, 2, 512 });
    }

    CHECK (sampler.freezeRate() == 12);
    CHECK (counter.allocations() == 0);
}
