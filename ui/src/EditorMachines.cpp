#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "hardware/HardwareView.h"
#include "PanelRenderer.h"

#include <decatrack/core/session/ControlMapping.h>
#include <decatrack/core/session/SampleSaving.h>
#include <decatrack/core/session/SlotEditing.h>

#include <cmath>

// Machines sans sample (module 2.10) : choix de la machine (page SETUP, encodeur E), touches REC1..3
// du looper d'une piste Pickup, et ce que montre l'écran à la place de la forme d'onde.
namespace decatrack
{
    namespace
    {
        juce::String utf8 (const char* text) { return juce::String (juce::CharPointer_UTF8 (text)); }

        juce::String inputName (const model::TrackSound& sound)
        {
            return juce::String (session::formatParam (model::ParamId::InSource, sound.param (model::ParamId::InSource)));
        }

        const char* stateName (live::LooperState state)
        {
            switch (state)
            {
                case live::LooperState::Empty:       return "EMPTY";
                case live::LooperState::Recording:   return "RECORDING";
                case live::LooperState::Playing:     return "PLAYING";
                case live::LooperState::Overdubbing: return "OVERDUB";
                case live::LooperState::Stopped:     return "STOP";
                case live::LooperState::Replacing:   return "REPLACE";
            }

            return "";
        }
    }

    int DecaTrackEditor::shownPage() const
    {
        return session::machinePage (page, sound (selectedTrack).machine);
    }

    void DecaTrackEditor::setMachineKnob (float position, std::uint64_t mergeId)
    {
        const int track = selectedTrack;
        const auto ref = editRef();
        const auto wanted = session::knobToMachine (position);
        const auto current = sound (track).machine;
        const auto next = session::reachableMachine (project, track, current, wanted); // saute les interdites

        if (project.octatrack)
            hardwareView->showMachinePanel(); // les machines permises, les autres barrées

        if (next == current)
        {
            // Piste non conforme tournée du mauvais côté : le refus dit pourquoi rien ne bouge.
            if (wanted != current && ! project.allowsMachine (track, current))
                refuseMachine (track, wanted);

            return;
        }

        processor.editProject ("Machine T" + std::to_string (track + 1), [&] (model::Project& p)
        {
            p.editPart (ref.bank, p.pattern (ref.bank, ref.pattern).partIndex).track (track).machine = next;
        }, mergeId);
        refreshProject();
        syncFx1Page(); // FX1 devient CTRL1 sur une piste MIDI, et inversement
    }

    // La boucle devient un sample : WAV à côté du projet (ou dans Documents/HEXADECA/Pickup), slot Flex libre,
    // la piste passe en Flex (annulable), puis l'éditeur de sample s'ouvre.
    void DecaTrackEditor::freezePickup()
    {
        const int track = selectedTrack;
        render::MultiChannelBuffer audio;

        if (refuseMachine (track, model::MachineType::Flex)) // la piste passerait en FLEX
            return;

        if (! processor.getEngine().looperCopy (track, audio))
        {
            showMessage ("NO LOOP YET");
            return;
        }

        const auto projectFile = processor.getEngine().projectFile();
        auto folder = projectFile.empty() ? juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("HEXADECA")
                                          : juce::File (juce::String::fromUTF8 (session::utf8FromPath (projectFile.parent_path()).c_str()));
        folder = folder.getChildFile ("Pickup");

        if (! folder.createDirectory().wasOk())
        {
            showMessage ("CANNOT WRITE WAV");
            return;
        }

        const auto base = session::pathFromUtf8 (folder.getChildFile ("T" + juce::String (track + 1) + ".wav").getFullPathName().toStdString());
        const auto target = session::freeSiblingPath (base, "loop");

        if (! session::saveSampleFile (target, audio, sampleRateShown()))
        {
            showMessage ("CANNOT WRITE WAV");
            return;
        }

        const auto ref = editRef();
        const auto file = session::utf8FromPath (target);
        int slot = -1;
        processor.editProject ("Pickup to sample T" + std::to_string (track + 1), [&] (model::Project& p)
        {
            slot = session::assignFlexSample (p, ref, track, file);
        });

        if (slot < 0)
        {
            showMessage ("NO FREE FLEX SLOT");
            return;
        }

        refreshProject();
        refreshSample();
        showMessage ("LOOP SAVED : FLEX " + juce::String (slot + 1));
        toggleSliceEditor();
    }

    void DecaTrackEditor::toggleMonitor()
    {
        const int track = selectedTrack;
        const auto ref = editRef();
        const bool off = sound (track).param (model::ParamId::LoopMonitor) >= 1.5f;

        processor.editProject ("Monitor T" + std::to_string (track + 1), [&] (model::Project& p)
        {
            p.editPart (ref.bank, p.pattern (ref.bank, ref.pattern).partIndex).track (track).setParam (model::ParamId::LoopMonitor, off ? 0.0f : 2.0f);
        }, 0);
        showMessage (off ? "MONITOR ON" : "MONITOR OFF");
    }

    void DecaTrackEditor::pressLooperKey (live::LooperCommand command)
    {
        // Le looper suit le pattern montré : en lecture, c'est celui qui joue.
        processor.getEngine().looperCommand (selectedTrack, command);
    }

    void DecaTrackEditor::refreshLooper()
    {
        live::LooperStatus next;

        if (sound (selectedTrack).machine == model::MachineType::Pickup)
            next = processor.getEngine().looperStatus (selectedTrack);

        const auto tenths = [this] (std::int64_t frames) { return (std::int64_t) ((double) frames * 10.0 / sampleRateShown()); };

        // Forme d'onde : relue tant que la boucle bouge (enregistrement, overdub, remplacement).
        std::vector<float> wave;
        const bool writing = next.state == live::LooperState::Recording || next.state == live::LooperState::Overdubbing
                             || next.state == live::LooperState::Replacing;

        if (next.state != live::LooperState::Empty && (writing || looperWave.empty() || next.frames != looperStatus.frames))
        {
            constexpr int kBins = 160;
            wave.resize (kBins);

            if (processor.getEngine().looperPeaks (selectedTrack, wave.data(), kBins) == 0)
                wave.clear();
        }
        else if (next.state != live::LooperState::Empty)
        {
            wave = looperWave;
        }

        if (next.state != looperStatus.state || next.armed != looperStatus.armed || tenths (next.frames) != tenths (looperStatus.frames)
            || next.backwards != looperStatus.backwards || std::abs (next.position - looperStatus.position) > 0.004f
            || wave != looperWave)
        {
            looperStatus = next;
            looperWave = std::move (wave);
            repaint();
        }
    }

    double DecaTrackEditor::sampleRateShown() const
    {
        const double rate = processor.getSampleRate();
        return rate > 0.0 ? rate : 48000.0;
    }

    void DecaTrackEditor::looperKeyLook (int key, ui::KeyLook& look) const
    {
        const bool recording = looperStatus.state == live::LooperState::Recording
                               || looperStatus.state == live::LooperState::Overdubbing
                               || looperStatus.state == live::LooperState::Replacing;

        if (sound (selectedTrack).machine != model::MachineType::Pickup) // recorder (module 2.9)
        {
            if (key == ui::kKeyLoopRec)
            {
                // Rouge seulement quand il enregistre : le mode des réglages (Maj + REC1) se voit sur R.TRIG.
                look.light = recorderStatus.recording ? ui::colours::red : ui::colours::accent;
                look.glow = recorderStatus.recording ? 1.0f : (recorderStatus.armed ? 0.5f : look.glow);
            }

            return;
        }

        if (key == ui::kKeyLoopRec)
        {
            look.light = recording ? ui::colours::red : ui::colours::accent;
            look.glow = recording ? 1.0f : (looperStatus.armed ? 0.5f : look.glow);
        }
        else if (key == ui::kKeyLoopStop && looperStatus.state == live::LooperState::Stopped)
        {
            look.glow = 1.0f;
        }
    }

    void DecaTrackEditor::fillMachineScreen (ui::ScreenInfo& info) const
    {
        const auto& s = sound (selectedTrack);

        if (! model::isLiveMachine (s.machine))
            return;

        const auto number = [] (int track) { return "T" + juce::String (track + 1); };
        info.fileName.clear();
        info.sampleState.clear();
        info.overview.clear();

        if (s.machine == model::MachineType::Thru)
        {
            bool gated = false;

            for (int step = 0; step < trackLength(); ++step)
                gated = gated || pattern().step (selectedTrack, step).trig == model::TrigType::Sample;

            info.slotText = "THRU IN " + juce::String (inputName (s));
            info.liveTitle = utf8 ("INPUT " "E ") + inputName (s);
            info.liveLines.add (gated ? "Gate: trigs (ADSR, Gate)" : "Gate: always open");
            info.liveLines.add (gated ? "No trig: always open" : "With trigs: rhythmic gate");
        }
        else if (s.machine == model::MachineType::Neighbor)
        {
            info.slotText = "NEIGHBOR";
            info.liveTitle = selectedTrack > 0 ? number (selectedTrack - 1) + " > " + number (selectedTrack) : juce::String ("SILENCE");

            if (selectedTrack > 0)
            {
                info.liveLines.add ("Filter, EQ, FX of " + number (selectedTrack));
                info.liveLines.add (number (selectedTrack - 1) + " leaves the main mix");
            }
            else
            {
                info.liveLines.add (utf8 ("No track before T1"));
            }
        }
        else
        {
            const auto status = looperStatus;
            const double seconds = (double) status.frames / sampleRateShown();
            const auto value = [&s] (model::ParamId id) { return juce::String (session::formatParam (id, s.param (id))); };
            info.slotText = "PICKUP IN " + value (model::ParamId::RecSource);
            info.liveTitle = juce::String (stateName (status.state)) + (status.armed ? utf8 (" (ARMED)") : juce::String());

            if (status.state == live::LooperState::Empty)
                info.liveLines.add ("QREC " + value (model::ParamId::RecQuant) + "  RLEN " + value (model::ParamId::RecLength)
                                    + "  " + value (model::ParamId::RecTrig));
            else
                info.liveLines.add (juce::String (seconds, 1) + " s"
                                    + (status.state == live::LooperState::Recording ? juce::String()
                                       : status.synced ? "  " + juce::String (status.quarters,
                                                                              status.quarters == std::floor (status.quarters) ? 0 : 2) + " beat"
                                                       : juce::String ("  free")));

            info.liveWave = status.state != live::LooperState::Empty && ! looperWave.empty();
            info.liveRecording = status.state == live::LooperState::Recording;

            if (info.liveWave)
            {
                info.overview = looperWave;
                info.start = 0.0f;
                info.length = 1.0f;
                info.playheads.clear();

                if (status.state == live::LooperState::Recording)
                    info.playheads.emplace_back (1.0f, false); // tête d'écriture au bout de ce qui est enregistré
                else if (status.state != live::LooperState::Stopped)
                    info.playheads.emplace_back (status.position, status.backwards);
            }

            info.liveLines.add (juce::String ("MON ") + value (model::ParamId::LoopMonitor) + "  DIR " + value (model::ParamId::LoopDirection));
            info.liveLines.add ("REC1 rec / dub  REC2 play  REC3 clear");
            info.liveLines.add ("Shift+REC1 / 2: setup  Shift+REC3: x2");
        }
    }

    // ---- Indicateurs des pistes à l'écran ---------------------------------------------------------

    // Suit les pistes qui sonnent et les loopers ; redessine quand un indicateur change.
    void DecaTrackEditor::refreshTracks()
    {
        const auto& engine = processor.getEngine();
        const auto sounding = engine.soundingTracks();
        std::array<ui::TrackState, kNumTracks> states {};

        for (int t = 0; t < kNumTracks; ++t)
        {
            const bool playingNow = (sounding & (1u << t)) != 0;
            auto state = playingNow ? ui::TrackState::Playing : ui::TrackState::Stopped;

            if (sound (t).machine == model::MachineType::Pickup)
            {
                switch (engine.looperStatus (t).state)
                {
                    case live::LooperState::Recording:   state = ui::TrackState::Recording; break;
                    case live::LooperState::Replacing:
                    case live::LooperState::Overdubbing: state = ui::TrackState::Overdubbing; break;
                    case live::LooperState::Playing:     state = ui::TrackState::Playing; break;
                    case live::LooperState::Empty:
                    case live::LooperState::Stopped:     state = ui::TrackState::Stopped; break;
                }
            }

            if (engine.recorderStatus (t).recording) // module 2.9
                state = ui::TrackState::Recording;

            states[(size_t) t] = state;
        }

        if (states != trackStates)
        {
            trackStates = states;
            repaint();
        }
    }
}
