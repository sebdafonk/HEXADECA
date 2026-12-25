#include <catch2/catch_test_macros.hpp>

#include <decatrack/core/live/RecorderRack.h>
#include <decatrack/core/model/ProjectSerializer.h>
#include <decatrack/core/session/LockEditing.h>
#include <decatrack/core/session/PatternEditing.h>
#include <decatrack/core/session/SlotEditing.h>
#include <decatrack/core/session/TrigEditing.h>

#include <vector>

// Recorder seul, et tout ce que le module 2.9 ajoute au projet.
using namespace decatrack;
using model::ParamId;

namespace
{
    constexpr std::int64_t kCapacity = 1000;

    struct Rig
    {
        Rig()
        {
            recorder.setBuffer (buffer.data(), kCapacity);
            recorder.prepare (48000.0);

            for (std::size_t i = 0; i < a.size(); ++i)
            {
                a[i] = static_cast<float> (i + 1);
                b[i] = -static_cast<float> (i + 1);
            }
        }

        void run (std::int64_t from, int count) { recorder.process (from, a.data() + from, b.data() + from, count); }
        float left (std::int64_t frame) const { return buffer[static_cast<std::size_t> (frame)]; }
        float right (std::int64_t frame) const { return buffer[static_cast<std::size_t> (kCapacity + frame)]; }

        std::vector<float> buffer = std::vector<float> (2 * kCapacity, 0.0f);
        std::vector<float> a = std::vector<float> (4000), b = std::vector<float> (4000);
        live::Recorder recorder;
    };
}

TEST_CASE ("A recorder writes the planned length and blends the seam", "[core][recorder]")
{
    Rig rig;
    CHECK_FALSE (rig.recorder.view().playable);

    rig.recorder.start (model::InputSource::Stereo, 500);
    CHECK (rig.recorder.view().playable);
    CHECK (rig.recorder.view().numFrames == 500); // durée prévue, dès le départ

    rig.run (0, 300);
    CHECK (rig.recorder.status().recording);
    CHECK (rig.recorder.status().frames == 300);

    rig.run (300, 700);
    CHECK_FALSE (rig.recorder.status().recording);
    CHECK (rig.recorder.view().numFrames == 500);
    CHECK (rig.left (200) == 201.0f);
    CHECK (rig.right (499) == -500.0f);
    // Raccord (2 ms = 96 trames) : la première trame devient la suite de l'entrée.
    CHECK (rig.left (0) == 501.0f);
    CHECK (rig.left (96) == 97.0f);
    CHECK_FALSE (rig.recorder.isWriting());
}

TEST_CASE ("A recorder reads input A or B and stops at its capacity", "[core][recorder]")
{
    Rig rig;
    rig.recorder.start (model::InputSource::B, 0); // MAX
    rig.run (0, 2000);
    CHECK (rig.recorder.view().numFrames == kCapacity);
    CHECK (rig.left (500) == -501.0f);
    CHECK (rig.right (500) == -501.0f);

    rig.recorder.start (model::InputSource::A, 0);
    rig.run (2000, 100);
    rig.recorder.stop();
    CHECK (rig.recorder.view().numFrames == 100);
    CHECK (rig.left (99) == 2100.0f);

    rig.recorder.clear();
    CHECK_FALSE (rig.recorder.view().playable);
    CHECK (rig.recorder.view().numFrames == 100); // les notes en cours lisent encore
}

TEST_CASE ("REC waits for its boundary and the same key cancels", "[core][recorder]")
{
    Rig rig;
    live::LoopClock clock;
    clock.playing = true;
    clock.samplesPerQuarter = 1000.0;
    clock.sample = 10; // frontière suivante de la noire : 1000

    rig.recorder.command (live::RecorderCommand::Record, clock, model::LoopQuantize::Beat, model::InputSource::Stereo, 200);
    CHECK (rig.recorder.status().armed);
    rig.run (10, 1400);
    CHECK (rig.left (200 - 1) == 1200.0f); // parti à l'échantillon 1000

    Rig other;
    other.recorder.command (live::RecorderCommand::Record, clock, model::LoopQuantize::Beat, model::InputSource::Stereo, 200);
    other.recorder.command (live::RecorderCommand::Record, clock, model::LoopQuantize::Beat, model::InputSource::Stereo, 200);
    CHECK_FALSE (other.recorder.status().armed);
    other.run (10, 2000);
    CHECK_FALSE (other.recorder.view().playable);
}

TEST_CASE ("Record trigs live beside the step trig and survive the project file", "[core][recorder][session]")
{
    model::Project project;
    const session::PatternRef ref {};
    const auto step = [&] () -> const model::Step& { return project.pattern (0, 0).step (2, 4); };

    CHECK (session::toggleRecordTrig (project, ref, 2, 4));
    CHECK_FALSE (step().hasTrig());
    CHECK (session::setStepCondition (project, ref, 2, 4, model::makeCondition (static_cast<int> (model::ConditionType::First), 0, 0)));
    session::toggleTrig (project, ref, 2, 4);
    CHECK (step().record);
    CHECK (step().trig == model::TrigType::Sample);
    session::toggleTrig (project, ref, 2, 4);
    CHECK (step().record);
    CHECK_FALSE (step().hasTrig());
    CHECK_FALSE (step().condition.isNone());

    // Un p-lock sur le pas, puis retiré : le trig d'enregistrement reste.
    session::setStepLock (project, ref, 2, 4, ParamId::RecLength, 4.0f);
    session::clearStepLocks (project, ref, 2, 4);
    CHECK (step().record);
    CHECK_FALSE (step().hasTrig());

    auto& sound = project.editPart (0, 0).track (0);
    sound.sampleSlot = recorderSlot (2);
    sound.setParam (ParamId::RecSource, 2.0f);
    project.setSampleSetup (model::MachineType::Flex, recorderSlot (2), model::makeSampleSetup (8, 120.0f));

    const auto result = model::loadProject (model::saveProject (project));
    REQUIRE (result.ok());
    const auto& loaded = result.project;
    CHECK (loaded == project);
    CHECK (loaded.sampleSetup (model::MachineType::Flex, recorderSlot (2)).slices == 8);

    CHECK_FALSE (session::toggleRecordTrig (project, ref, 2, 4));
    CHECK (step().isDefault());
}

TEST_CASE ("Recorder slots are Flex slots without a file", "[core][recorder][session]")
{
    model::Project project;
    const session::PatternRef ref {};

    CHECK (session::setTrackSlot (project, ref, 1, recorderSlot (0)));
    CHECK (session::trackSlot (project, ref, 1) == recorderSlot (0));
    CHECK (session::slotFile (project, false, recorderSlot (0)).empty());
    CHECK (session::setSampleLock (project, ref, 1, 3, recorderSlot (kNumTracks - 1)));
    CHECK (session::stepSlot (project, ref, 1, 3) == recorderSlot (kNumTracks - 1));
    CHECK_FALSE (session::setTrackSlot (project, ref, 1, recorderSlot (kNumTracks - 1) + 1));

    // Charger un fichier sur une piste qui lit un recorder prend un vrai slot.
    CHECK (session::assignFlexSample (project, ref, 1, "kick.wav") == 0);

    model::Project streamed;
    streamed.editPart (0, 0).track (1).machine = model::MachineType::Static;
    CHECK_FALSE (session::setTrackSlot (streamed, ref, 1, recorderSlot (0)));
}

TEST_CASE ("Only the recorders used by the project get a buffer", "[core][recorder]")
{
    model::Project project;
    CHECK (live::recorderTracks (project) == 0u);

    session::toggleRecordTrig (project, {}, 3, 0);
    project.editPart (0, 1).track (0).sampleSlot = recorderSlot (5);
    session::setSampleLock (project, {}, 0, 2, recorderSlot (6));
    CHECK (live::recorderTracks (project) == ((1u << 3) | (1u << 5) | (1u << 6)));
}

TEST_CASE ("Fade in and fade out shape a recording, the fade out being added after it", "[core][recorder]")
{
    Rig rig;
    live::RecorderSetup setup;
    setup.lengthFrames = 400;
    setup.fadeInFrames = 100;
    setup.fadeOutFrames = 100;
    rig.recorder.start (setup);
    CHECK (rig.recorder.view().numFrames == 500);
    rig.run (0, 900);
    CHECK_FALSE (rig.recorder.status().recording);
    CHECK (rig.left (0) == 0.0f);
    CHECK (rig.left (50) == 25.5f);
    CHECK (rig.left (300) == 301.0f);
    CHECK (rig.left (450) == 225.5f);
    CHECK_FALSE (rig.recorder.isWriting()); // pas de raccord avec des fondus

    // Arrêt par la touche : le fondu part de là.
    setup.fadeInFrames = 0;
    rig.recorder.start (setup);
    rig.run (0, 200);
    rig.recorder.stop();
    CHECK (rig.recorder.view().numFrames == 300);
    rig.run (200, 200);
    CHECK_FALSE (rig.recorder.status().recording);
}

TEST_CASE ("TRIG ONE restarts, HOLD records while the key is held, A+B sums", "[core][recorder]")
{
    Rig rig;
    live::LoopClock clock;
    live::RecorderSetup setup;
    setup.mode = model::RecTrigMode::One;

    const auto press = [&] (live::RecorderCommand command)
    {
        rig.recorder.command (command, clock, model::LoopQuantize::Off, setup);
    };

    press (live::RecorderCommand::Record);
    rig.run (0, 300);
    clock.sample = 300;
    press (live::RecorderCommand::Record); // relance
    rig.run (300, 100);
    CHECK (rig.recorder.status().recording);
    CHECK (rig.recorder.status().frames == 100);
    rig.recorder.stop();

    setup.mode = model::RecTrigMode::Hold;
    clock.sample = 1000;
    press (live::RecorderCommand::Record);
    rig.run (1000, 200);
    press (live::RecorderCommand::Record); // sans effet
    clock.sample = 1200;
    press (live::RecorderCommand::Release);
    rig.run (1200, 100);
    CHECK_FALSE (rig.recorder.status().recording);
    CHECK (rig.recorder.view().numFrames == 200);

    setup.mode = model::RecTrigMode::One2;
    setup.input = model::InputSource::Sum; // ici a = -b
    rig.recorder.start (setup);
    rig.run (0, 300);
    CHECK (rig.left (200) == 0.0f);
}
