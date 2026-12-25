#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <decatrack/core/live/Looper.h>
#include <decatrack/core/live/LooperMemory.h>

#include <functional>
#include <vector>

// Looper d'une piste Pickup (module 2.10), piloté seul : horloge musicale fabriquée à la main.
using namespace decatrack;
using Catch::Approx;
using live::LooperCommand;
using live::LooperState;

namespace
{
    constexpr int kCapacity = 20000;
    constexpr int kDeclick = 96; // 2 ms à 48 kHz

    // Entrée A = n / 65536 à l'échantillon n ; B = -A.
    float ramp (std::int64_t n) { return static_cast<float> (static_cast<double> (n) / 65536.0); }

    struct Rig
    {
        Rig()
        {
            looper.prepare (48000.0);
            looper.setBuffer (buffer.data(), kCapacity);
            clock.playing = true;
            clock.samplesPerQuarter = 1000.0;
            clock.patternQuarters = 4.0;
            settings.quantize = model::LoopQuantize::Beat;
            settings.monitor = model::MonitorMode::Off;
            looper.setSettings (settings);
        }

        void press (LooperCommand command) { looper.command (command, clock); }

        // Traite n échantillons et renvoie la sortie gauche.
        std::vector<float> run (int n)
        {
            std::vector<float> a (static_cast<std::size_t> (n)), b (a.size()), left (a.size()), right (a.size());

            for (int i = 0; i < n; ++i)
            {
                a[static_cast<std::size_t> (i)] = ramp (clock.sample + i);
                b[static_cast<std::size_t> (i)] = -a[static_cast<std::size_t> (i)];
            }

            looper.process (clock, a.data(), b.data(), left.data(), right.data(), n);
            clock.sample += n;
            return left;
        }

        std::vector<float> buffer = std::vector<float> (2 * kCapacity, 0.0f);
        live::Looper looper;
        live::LooperSettings settings;
        live::LoopClock clock;
    };
}

TEST_CASE ("A synced loop records whole beats from the next boundary", "[core][looper]")
{
    Rig rig;
    rig.run (500);
    rig.press (LooperCommand::Record); // à 500 : départ à 1000
    CHECK (rig.looper.status().armed);
    rig.run (1000);
    CHECK (rig.looper.status().state == LooperState::Recording);
    CHECK (rig.looper.status().frames == 500);
    rig.press (LooperCommand::Stop); // fin à la frontière suivante : 2000
    rig.run (1000);

    auto status = rig.looper.status();
    CHECK (status.state == LooperState::Playing);
    CHECK (status.synced);
    CHECK (status.frames == 1000);
    CHECK (status.quarters == 1.0);

    rig.run (500); // 2500..3000 -> 3000
    const auto out = rig.run (1000);
    CHECK (out[500] == ramp (1500)); // 3500 : trame 500 de la boucle partie à 1000
}

TEST_CASE ("A synced loop follows the tempo and is silent when the transport stops", "[core][looper]")
{
    Rig rig;
    rig.press (LooperCommand::Record);
    rig.run (500);
    rig.press (LooperCommand::Stop);
    rig.run (1500); // boucle d'une noire = [0, 1000), lecture jusqu'à 2000

    // Tempo divisé par deux à 2000 (noire 2) : la boucle avance deux fois moins vite.
    rig.clock.anchorPpq = 2.0;
    rig.clock.anchorSample = 2000;
    rig.clock.samplesPerQuarter = 2000.0;
    const auto slow = rig.run (2000);
    CHECK (slow[1000] == ramp (500));

    rig.clock.playing = false;
    rig.clock.anchorPpq = 3.0;
    rig.looper.transportStopped (rig.clock);
    const auto stopped = rig.run (500);
    CHECK (stopped[400] == 0.0f);
    CHECK (rig.looper.status().state == LooperState::Playing);
}

TEST_CASE ("Record armed while stopped waits for the transport", "[core][looper]")
{
    Rig rig;
    rig.clock.playing = false;
    rig.press (LooperCommand::Record);
    rig.run (700);
    CHECK (rig.looper.status().state == LooperState::Empty);
    CHECK (rig.looper.status().armed);

    rig.clock.playing = true;
    rig.clock.anchorSample = rig.clock.sample;
    rig.looper.transportMoved (rig.clock);
    rig.run (100);
    CHECK (rig.looper.status().state == LooperState::Recording);
    CHECK (rig.looper.status().frames == 100);

    // L'arrêt termine l'enregistrement à la frontière suivante.
    rig.clock.playing = false;
    rig.clock.anchorPpq = 0.1;
    rig.looper.transportStopped (rig.clock);
    rig.run (1000);
    CHECK (rig.looper.status().state == LooperState::Playing);
    CHECK (rig.looper.status().frames == 1000);
}

TEST_CASE ("The same key cancels an armed looper action", "[core][looper]")
{
    Rig rig;
    rig.run (100);
    rig.press (LooperCommand::Record);
    rig.press (LooperCommand::Record);
    rig.run (2000);
    CHECK (rig.looper.status().state == LooperState::Empty);

    rig.press (LooperCommand::Record);
    rig.press (LooperCommand::Stop); // annule aussi l'attente
    rig.run (2000);
    CHECK (rig.looper.status().state == LooperState::Empty);
}

TEST_CASE ("A free loop ignores the transport and can be stopped and cleared", "[core][looper]")
{
    Rig rig;
    rig.settings.quantize = model::LoopQuantize::Off;
    rig.looper.setSettings (rig.settings);
    rig.clock.playing = false;
    rig.press (LooperCommand::Record);
    rig.run (3000);
    rig.press (LooperCommand::Stop);
    rig.run (3000);
    CHECK (rig.looper.status().state == LooperState::Playing);
    CHECK_FALSE (rig.looper.status().synced);
    CHECK (rig.run (3000)[1000] == ramp (1000));

    rig.press (LooperCommand::Stop);
    CHECK (rig.run (1000)[500] == 0.0f);
    rig.press (LooperCommand::Stop); // relance au début
    CHECK (rig.run (2000)[1500] == ramp (1500));

    rig.press (LooperCommand::Clear);
    CHECK (rig.run (1000)[500] == 0.0f);
    CHECK (rig.looper.status().state == LooperState::Empty);
    CHECK (rig.looper.isIdle());
}

TEST_CASE ("Overdub keeps the feedback share of the loop", "[core][looper]")
{
    Rig rig;
    rig.settings.quantize = model::LoopQuantize::Off;
    rig.settings.feedback = 0.5f;
    rig.looper.setSettings (rig.settings);
    rig.press (LooperCommand::Record);
    rig.run (2000);
    rig.press (LooperCommand::Stop);
    rig.run (2000);                    // premier tour
    rig.press (LooperCommand::Record); // overdub sur le deuxième (entrée 4000..6000)
    const auto during = rig.run (2000);
    CHECK (during[1000] == ramp (1000)); // on entend l'ancien contenu
    rig.press (LooperCommand::Stop);
    const auto after = rig.run (2000);
    CHECK (after[1000] == Approx (0.5f * ramp (1000) + ramp (5000)));
}

TEST_CASE ("A full looper buffer closes the loop", "[core][looper]")
{
    Rig rig;
    rig.settings.quantize = model::LoopQuantize::Off;
    rig.looper.setSettings (rig.settings);
    rig.press (LooperCommand::Record);
    rig.run (kCapacity + 4000);
    CHECK (rig.looper.status().state == LooperState::Playing);
    CHECK (rig.looper.status().frames == kCapacity);
    const auto out = rig.run (1000);
    CHECK (out[0] == ramp (4000));
}

TEST_CASE ("Monitor modes decide when the input is heard", "[core][looper]")
{
    for (const auto mode : { model::MonitorMode::Auto, model::MonitorMode::On, model::MonitorMode::Off })
    {
        Rig rig;
        rig.settings.quantize = model::LoopQuantize::Off;
        rig.settings.monitor = mode;
        rig.looper.setSettings (rig.settings);
        const bool on = mode == model::MonitorMode::On;
        const bool autoMode = mode == model::MonitorMode::Auto;

        CHECK (rig.run (500)[400] == (on || autoMode ? ramp (400) : 0.0f)); // vide
        rig.press (LooperCommand::Record);
        CHECK (rig.run (2000)[1000] == (on || autoMode ? ramp (1500) : 0.0f));
        rig.press (LooperCommand::Stop);
        const auto playing = rig.run (2000);
        CHECK (playing[1000] == Approx (ramp (500 + 1000) + (on ? ramp (3500) : 0.0f)));
    }
}

TEST_CASE ("Looper buffers are allocated only for Pickup tracks", "[core][looper]")
{
    model::Project project;
    project.editPart (3, 1).track (2).machine = model::MachineType::Pickup;
    project.editPart (0, 0).track (4).machine = model::MachineType::Thru;
    CHECK (live::pickupTracks (project) == 1u << 2);

    live::LooperMemory memory;
    memory.reserve (live::pickupTracks (project)); // avant prepare : rien
    CHECK (memory.data (2) == nullptr);
    memory.setCapacity (1000);
    auto* const first = memory.data (2);
    CHECK (first != nullptr);
    CHECK (memory.data (4) == nullptr);

    memory.reserve (1u << 4);
    CHECK (memory.data (4) != nullptr);
    memory.setCapacity (1000); // même capacité : mêmes tampons
    CHECK (memory.data (2) == first);
}

namespace
{
    // Boucle libre, sans écoute de l'entrée.
    void freeLoop (Rig& rig)
    {
        rig.settings.quantize = model::LoopQuantize::Off;
        rig.clock.playing = false;
        rig.looper.setSettings (rig.settings);
    }
}

TEST_CASE ("RLEN ends a recording into overdub, and REC toggles overdub and replace", "[core][looper]")
{
    Rig rig;
    rig.settings.lengthQuarters = 2.0; // 2000 échantillons
    freeLoop (rig);
    rig.press (LooperCommand::Record);
    rig.run (2000);
    CHECK (rig.looper.status().state == LooperState::Overdubbing);
    CHECK (rig.looper.status().frames == 2000);

    rig.press (LooperCommand::Record);
    rig.run (2000); // remplacement : entrée 2000..4000
    CHECK (rig.looper.status().state == LooperState::Replacing);
    rig.press (LooperCommand::Record);
    rig.run (1);
    CHECK (rig.looper.status().state == LooperState::Overdubbing);
    rig.press (LooperCommand::Stop);
    rig.run (1999);
    CHECK (rig.looper.status().state == LooperState::Playing);
    CHECK (rig.run (2000)[1000] == Approx (ramp (3000)));
    rig.press (LooperCommand::Record);
    rig.run (1);
    CHECK (rig.looper.status().state == LooperState::Overdubbing);
}

TEST_CASE ("TRIG ONE restarts and PLAY skips the overdub, HOLD follows the key", "[core][looper]")
{
    Rig rig;
    rig.settings.mode = model::RecTrigMode::One;
    rig.settings.lengthQuarters = 1.0;
    freeLoop (rig);
    rig.press (LooperCommand::Record);
    rig.run (600);
    rig.press (LooperCommand::Record); // recommence
    rig.run (600);
    CHECK (rig.looper.status().state == LooperState::Recording);
    CHECK (rig.looper.status().frames == 600);
    rig.press (LooperCommand::Stop);
    rig.run (600);
    CHECK (rig.looper.status().state == LooperState::Playing);
    CHECK (rig.looper.status().frames == 1000);

    Rig held;
    held.settings.mode = model::RecTrigMode::Hold;
    freeLoop (held);
    held.press (LooperCommand::Record);
    held.run (800);
    held.press (LooperCommand::Release);
    held.run (100);
    CHECK (held.looper.status().state == LooperState::Playing);
    CHECK (held.looper.status().frames == 800);
    held.press (LooperCommand::Record);
    held.run (100);
    CHECK (held.looper.status().state == LooperState::Overdubbing);
    held.press (LooperCommand::Release);
    held.run (100);
    CHECK (held.looper.status().state == LooperState::Playing);
}

TEST_CASE ("A Pickup loop can be reversed, pitched and doubled", "[core][looper]")
{
    Rig rig;
    freeLoop (rig);
    rig.press (LooperCommand::Record);
    rig.run (1000);
    rig.press (LooperCommand::Stop);
    CHECK (rig.run (1000)[100] == ramp (100));

    rig.settings.direction = model::LoopDirectionMode::Reverse;
    rig.looper.setSettings (rig.settings);
    CHECK (rig.run (1000)[100] == ramp (899));

    rig.settings.direction = model::LoopDirectionMode::Forward;
    rig.settings.pitchRatio = 2.0;
    rig.looper.setSettings (rig.settings);
    CHECK (rig.run (1000)[100] == ramp (200));

    rig.settings.pitchRatio = 1.0;
    rig.looper.setSettings (rig.settings);
    rig.press (LooperCommand::Double);
    CHECK (rig.looper.status().frames == 2000);
    const auto twice = rig.run (2000);
    CHECK (twice[100] == ramp (100));
    CHECK (twice[1100] == ramp (100));
}

TEST_CASE ("OP GAIN only changes the volume and a slave takes its length from the master", "[core][looper]")
{
    Rig rig;
    rig.settings.gainOnly = true;
    rig.settings.feedback = 0.5f;
    freeLoop (rig);
    rig.press (LooperCommand::Record);
    rig.run (1000);
    rig.press (LooperCommand::Stop);
    rig.run (1000);
    rig.press (LooperCommand::Record); // « overdub » : la boucle baisse, rien ne s'ajoute
    rig.run (1000);
    rig.press (LooperCommand::Stop);
    CHECK (rig.run (1000)[500] == Approx (0.5f * ramp (500)));

    Rig slave;
    freeLoop (slave);
    slave.settings.lengthShift = 1; // X2
    slave.looper.setSettings (slave.settings);
    slave.looper.setMaster (rig.looper.asMaster());
    slave.press (LooperCommand::Record);
    slave.run (2500);
    CHECK (slave.looper.status().frames == 2000);
}

TEST_CASE ("Looper memory reports the bytes of the reserved buffers", "[core][looper]")
{
    live::LooperMemory memory;
    CHECK (memory.bytes() == 0);

    memory.setCapacity (1000);
    memory.reserve (0b101);
    CHECK (memory.bytes() == 2u * 2u * 1000u * sizeof (float));

    memory.reserve (0b111);
    CHECK (memory.bytes() == 3u * 2u * 1000u * sizeof (float));
}
