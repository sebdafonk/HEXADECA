#include "AllocationTracker.h"
#include "ReferenceFingerprint.h"
#include "SamplerTestSupport.h"

#include <decatrack/core/model/OctaMode.h>
#include <decatrack/core/render/RenderCompare.h>

#include <algorithm>
#include <cmath>

// Mode « Octatrack behaviour » : la piste master sur T8.
using namespace decatrack;
using decatrack::test::renderSamplerProject;
using model::MachineType;

namespace
{
    constexpr int kFirstMidi = model::kOctaAudioTracks; // T9
    constexpr int kMaster = model::kOctaMasterTrack;    // T8
    constexpr int kMainLeft = 0;

    // T1 : un trig sur un bruit en dents de scie.
    model::Project oneTrig (bool octa)
    {
        model::Project project;
        project.editPart (0, 0).track (0).sampleSlot = 0;
        project.editPart (0, 0).track (0).setParam (model::ParamId::Gate, 16.0f);
        project.editPattern (0, 0).step (0, 0).trig = model::TrigType::Sample;
        model::setOctaMode (project, octa);
        return project;
    }

    void lowPassMaster (model::Project& project)
    {
        auto& sound = project.editPart (0, 0).track (kMaster);
        sound.setParam (model::ParamId::FilterType, 1.0f);
        sound.setParam (model::ParamId::FilterFreq, 200.0f);
    }

    render::MultiChannelBuffer render1s (const model::Project& project, std::vector<int> blocks = { 512 })
    {
        test::VoiceSampleFixture fixture ("octa-mode", test::makeRamp (2, 20000), 48000);
        return renderSamplerProject (project, fixture, std::move (blocks), 0.5);
    }

    bool sameChannel (const render::MultiChannelBuffer& a, const render::MultiChannelBuffer& b, int channel)
    {
        return std::equal (a.channel (channel), a.channel (channel) + a.numFrames(), b.channel (channel));
    }

    float peak (const render::MultiChannelBuffer& buffer, int channel)
    {
        float result = 0.0f;

        for (std::int64_t i = 0; i < buffer.numFrames(); ++i)
            result = std::max (result, std::fabs (buffer.channel (channel)[i]));

        return result;
    }
}

TEST_CASE ("OctaMode processes the mix on T8", "[octa][master]")
{
    const auto plain = render1s (oneTrig (false));
    auto project = oneTrig (true);
    const auto octa = render1s (project);

    REQUIRE (peak (plain, kMainLeft) > 0.1f);
    CHECK (sameChannel (plain, octa, kMainLeft)); // T8 sans réglage laisse le mix intact

    lowPassMaster (project);
    const auto filtered = render1s (project);
    CHECK_FALSE (sameChannel (octa, filtered, kMainLeft));
    CHECK (sameChannel (octa, filtered, trackOutputBus (0) * kChannelsPerBus));
    CHECK (sameChannel (filtered, render1s (project, { 1, 37, 4096 }), kMainLeft));

    // Une piste après T8 (ici non conforme) passe aussi par le master.
    auto late = project;
    late.editPattern (0, 0).step (0, 0).trig = model::TrigType::None;
    late.editPattern (0, 0).step (kFirstMidi, 0).trig = model::TrigType::Sample;
    auto& sound = late.editPart (0, 0).track (kFirstMidi);
    sound.machine = MachineType::Flex;
    sound.sampleSlot = 0;
    sound.setParam (model::ParamId::Gate, 16.0f);
    CHECK (sameChannel (filtered, render1s (late), kMainLeft));
}

TEST_CASE ("OctaMode master on T8 does not allocate", "[octa][master]")
{
    constexpr int kBlock = 256;
    test::VoiceSampleFixture fixture ("octa-alloc", test::makeRamp (2, 20000), 48000);
    auto project = oneTrig (true);
    lowPassMaster (project);
    project.editPattern (0, 0).step (kFirstMidi, 1).trig = model::TrigType::Sample; // machine MIDI

    rt::SnapshotExchange<model::Project> projects;
    projects.publish (std::make_unique<model::Project> (project));
    render::SamplerProcessor sampler (projects, fixture.manager);
    Transport transport;
    transport.prepare (48000.0);
    transport.setInternalTempo (120.0);
    transport.setInternalPlaying (true);
    sampler.prepare (48000.0, kBlock, 2);

    std::vector<float> left (kBlock), right (kBlock);
    float* channels[] = { left.data(), right.data() };
    std::size_t allocations = 0;

    for (int b = 0; b < 200; ++b)
    {
        fixture.service();
        const test::ScopedAllocationCounter counter;
        transport.beginBlock (nullptr, kBlock);
        sampler.process (transport, { channels, 2, kBlock });
        allocations += counter.allocations();
    }

    CHECK (allocations == 0);
}

TEST_CASE ("OctaMode reference render matches stored fingerprint", "[octa][render][reference]")
{
    auto project = oneTrig (true);
    lowPassMaster (project);
    auto& pattern = project.editPattern (0, 0);
    pattern.step (kFirstMidi, 2).trig = model::TrigType::Sample; // trig MIDI : sans effet sur le son
    pattern.step (0, 4).trig = model::TrigType::Sample;

    const auto regular = render1s (project);
    const auto irregular = render1s (project, { 1, 37, 512, 100, 4096, 3 });
    CHECK (render::compareRenders (regular, irregular).identical);

    const auto print = test::referenceFingerprint (regular);
    INFO ("empreinte du tampon : 0x" << std::hex << print);
    CHECK (print == 0xd033717946c2e1ac);
}
