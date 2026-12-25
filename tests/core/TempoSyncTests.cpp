#include <decatrack/core/Transport.h>
#include <decatrack/core/model/ProjectSerializer.h>
#include <decatrack/core/render/OfflineRenderer.h>
#include <decatrack/core/render/SamplerProcessor.h>

#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <vector>

using namespace decatrack;

namespace
{
    // Hôte à 140 BPM, au milieu d'un morceau, en 3/4 : ni ce tempo ni cette position ne doivent
    // compter quand Sync est désactivé.
    HostPosition dawAt (double ppq, bool playing = true)
    {
        HostPosition host;
        host.isPlaying = playing;
        host.bpm = 140.0;
        host.hasPpq = true;
        host.ppqPosition = ppq;
        host.timeSigNumerator = 3;
        return host;
    }

    void block (Transport& transport, const HostPosition& host, bool sync, int numSamples = 512)
    {
        transport.beginBlock (transport.selectClock (&host, sync, false), numSamples);
    }

    // Le moteur dans un DAW sans Sync : comme le plugin, l'horloge est choisie avant applyTempo.
    class UnsyncedHost final : public render::RenderProcessor
    {
    public:
        explicit UnsyncedHost (render::SamplerProcessor& wrapped) : inner (wrapped) {}

        void prepare (double rate, int maxBlock, int channels) override { inner.prepare (rate, maxBlock, channels); }

        int applyTempo (Transport& transport, int maxSamples) noexcept override
        {
            const auto host = dawAt (64.0 + static_cast<double> (position) * 140.0 / (60.0 * 48000.0));
            transport.selectClock (&host, false, false); // nullptr : horloge interne
            return inner.applyTempo (transport, maxSamples);
        }

        void process (Transport& transport, const render::AudioBlockView& output) noexcept override
        {
            inner.process (transport, output);

            for (const auto& event : inner.midiOutput())
                if ((event.status & 0xf0) == 0x90 && event.velocity > 0)
                    notes.push_back (position + event.offset);

            position += output.numSamples;
        }

        std::vector<long long> notes;

    private:
        render::SamplerProcessor& inner;
        long long position = 0;
    };
}

TEST_CASE ("Sync desactive : l'hote lance et arrete, tempo et position restent internes", "[tempo][sync]")
{
    Transport transport;
    transport.prepare (48000.0);
    transport.setInternalTempo (90.0);

    block (transport, dawAt (17.25, false), false);
    CHECK_FALSE (transport.isPlaying());

    block (transport, dawAt (17.25), false);
    CHECK (transport.justStarted());
    CHECK (transport.getBpm() == 90.0);
    CHECK (transport.getBlockStartPpq() == 0.0);
    CHECK (transport.getTimeSigNumerator() == 3); // la mesure reste celle du DAW

    // Une boucle du DAW ne déplace rien : la lecture continue.
    const double expected = 512.0 / transport.getSamplesPerQuarter();
    block (transport, dawAt (4.0), false);
    CHECK_FALSE (transport.jumped());
    CHECK (transport.getBlockStartPpq() == expected);

    block (transport, dawAt (4.0, false), false);
    CHECK (transport.justStopped());

    block (transport, dawAt (9.0), false);
    CHECK (transport.justStarted());
    CHECK (transport.getBlockStartPpq() == 0.0);

    // Sync réactivé en lecture : on rejoint la position et le tempo de l'hôte.
    block (transport, dawAt (9.5), true);
    CHECK (transport.jumped());
    CHECK (transport.getBpm() == 140.0);
    CHECK (transport.getBlockStartPpq() == 9.5);
}

TEST_CASE ("Sync desactive : la grille est au tempo interne", "[tempo][sync]")
{
    Transport transport;
    transport.prepare (48000.0);
    transport.setInternalTempo (90.0); // une double-croche = 8000 échantillons

    std::vector<long long> ticks;

    for (long long position = 0; position < 31744; position += 512)
    {
        block (transport, dawAt (static_cast<double> (position) * 140.0 / (60.0 * 48000.0)), false);
        transport.forEachGridTick (0.25, [&] (int offset, std::int64_t) { ticks.push_back (position + offset); });
    }

    CHECK (ticks == std::vector<long long> { 0, 8000, 16000, 24000 });
}

TEST_CASE ("Sans hote, l'horloge interne joue a la demande quel que soit Sync", "[tempo][sync]")
{
    for (const bool sync : { false, true })
    {
        Transport transport;
        transport.prepare (48000.0);
        transport.setInternalTempo (100.0);

        transport.beginBlock (transport.selectClock (nullptr, sync, true), 512);
        CHECK (transport.justStarted());
        CHECK (transport.getBpm() == 100.0);

        transport.beginBlock (transport.selectClock (nullptr, sync, false), 512);
        CHECK (transport.justStopped());
    }
}

TEST_CASE ("Sync desactive : le tempo par pattern s'applique dans un DAW", "[tempo][sync]")
{
    // Deux patterns de 4 pas, un trig au premier : 120 puis 60 BPM, soit 24000 et 48000 échantillons.
    model::Project project;
    project.tempoSync = false;
    project.patternTempo = true;

    for (int p = 0; p < 2; ++p)
    {
        auto& pattern = project.editPattern (0, p);
        pattern.setLength (4);
        pattern.step (0, 0).trig = model::TrigType::Sample;
        pattern.setTempo (p == 0 ? 120.0 : 60.0);
    }

    project.setSelection ({ 0, { 0, 1 } });

    for (const int blockSize : { 37, 512 })
    {
        sample::SampleManagerConfig config;
        config.startThreads = false;
        sample::SampleManager manager (config);

        rt::SnapshotExchange<model::Project> projects;
        projects.publish (std::make_unique<model::Project> (project));

        render::SamplerProcessor sampler (projects, manager);
        UnsyncedHost host (sampler);

        render::OfflineRenderer renderer;
        render::RenderSettings settings;
        settings.sampleRate = 48000.0;
        settings.seconds = 3.0;
        settings.blockSize = blockSize;
        REQUIRE (renderer.render (settings, host));

        INFO ("bloc " << blockSize);
        CHECK (host.notes == std::vector<long long> { 0, 24000, 72000, 96000 });
    }
}

TEST_CASE ("Sync est enregistre avec le projet, seulement quand il est desactive", "[tempo][sync]")
{
    model::Project project;
    CHECK (project.tempoSync);
    const auto defaults = model::saveProject (project);

    project.tempoSync = false;
    const auto unsynced = model::saveProject (project);
    CHECK (unsynced.size() > defaults.size());

    const auto reloaded = model::loadProject (unsynced);
    REQUIRE (reloaded.ok());
    CHECK_FALSE (reloaded.project.tempoSync);
    CHECK (reloaded.project == project);

    project.tempoSync = true;
    CHECK (model::saveProject (project) == defaults);
}
