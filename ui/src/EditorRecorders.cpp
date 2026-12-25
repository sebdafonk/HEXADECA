#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <decatrack/core/session/ControlMapping.h>
#include <decatrack/core/session/SlotEditing.h>
#include <decatrack/core/session/TrigEditing.h>

// Recorders (module 2.9) : touches REC1..3 (hors pistes Pickup), mode des trigs d'enregistrement
// (Maj + REC1) avec sa page REC, et ce que montre l'écran d'un recorder.
namespace decatrack
{
    namespace
    {
        juce::String utf8 (const char* text) { return juce::String (juce::CharPointer_UTF8 (text)); }
        juce::String recorderName (int track) { return "R" + juce::String (track + 1); }
    }

    void DecaTrackEditor::pressRecKey (live::LooperCommand command, bool shift)
    {
        const bool looper = sound (selectedTrack).machine == model::MachineType::Pickup;

        // Maj + REC1 / REC2 : réglages d'enregistrement 1 ou 2 (et trigs d'enregistrement).
        if (shift && command != live::LooperCommand::Clear)
        {
            if (stepMode != StepMode::Record)
                setStepMode (StepMode::Record);

            page = command == live::LooperCommand::Record ? session::kRecPage : session::kRec2Page;
            repaint();
            return;
        }

        if (shift && looper) // Maj + REC3 : la boucle deux fois de suite
        {
            pressLooperKey (live::LooperCommand::Double);
            return;
        }

        if (command == live::LooperCommand::Record && lockStep >= 0 && ! looper)
        {
            toggleRecordStep (lockStep);
            return;
        }

        if (looper)
        {
            pressLooperKey (command);
            return;
        }

        const auto recorder = command == live::LooperCommand::Record ? live::RecorderCommand::Record
                            : command == live::LooperCommand::Stop   ? live::RecorderCommand::Stop
                                                                     : live::RecorderCommand::Clear;
        processor.getEngine().recorderCommand (selectedTrack, recorder);

        if (recorder == live::RecorderCommand::Clear)
            showMessage (recorderName (selectedTrack) + " EMPTY");
    }

    void DecaTrackEditor::releaseRecKey()
    {
        // Sans effet hors du mode HOLD : le noyau l'ignore.
        if (sound (selectedTrack).machine == model::MachineType::Pickup)
            pressLooperKey (live::LooperCommand::Release);
        else
            processor.getEngine().recorderCommand (selectedTrack, live::RecorderCommand::Release);
    }

    void DecaTrackEditor::toggleRecordStep (int step)
    {
        if (step >= trackLength())
            return;

        if (! recOn())
        {
            showRecOff();
            return;
        }

        const int track = selectedTrack;
        const auto ref = editRef();
        const auto label = "Rec T" + std::to_string (track + 1) + " P" + std::to_string (step + 1);
        processor.editProject (label, [&] (model::Project& p) { session::toggleRecordTrig (p, ref, track, step); });
        refreshProject();
        showMessage ("P" + juce::String (step + 1)
                     + (session::hasRecordTrig (project, ref, track, step) ? " REC " : " NO REC ") + recorderName (track));
    }

    // Entrer dans le mode montre la page REC ; en sortir rend la page d'avant.
    void DecaTrackEditor::showRecordPage (bool shown)
    {
        if (shown)
        {
            if (page != session::kRecPage && page != session::kRec2Page)
                pageBeforeRecord = page;

            page = session::kRecPage;
        }
        else if (page == session::kRecPage || page == session::kRec2Page)
        {
            page = pageBeforeRecord;
        }
    }

    void DecaTrackEditor::refreshRecorder()
    {
        const auto next = processor.getEngine().recorderStatus (selectedTrack);
        const auto tenths = [this] (std::int64_t frames) { return (std::int64_t) ((double) frames * 10.0 / sampleRateShown()); };

        if (next.recording != recorderStatus.recording || next.armed != recorderStatus.armed
            || next.filled != recorderStatus.filled || tenths (next.frames) != tenths (recorderStatus.frames))
        {
            recorderStatus = next;
            repaint();
        }
    }

    // L'écran montre le recorder sur la page REC, et quand la piste joue un slot Ri.
    void DecaTrackEditor::fillRecorderScreen (ui::ScreenInfo& info) const
    {
        const auto& s = sound (selectedTrack);
        const int slot = s.machine == model::MachineType::Flex ? currentSlot() : -1;
        const bool recPage = page == session::kRecPage || page == session::kRec2Page;

        if (! recPage && ! isRecorderSlot (slot))
            return;

        const int track = recPage ? selectedTrack : recorderOfSlot (slot);
        const auto status = track == selectedTrack ? recorderStatus : processor.getEngine().recorderStatus (track);
        const double seconds = (double) status.frames / sampleRateShown();
        const auto value = [&s] (model::ParamId id) { return juce::String (session::formatParam (id, s.param (id))); };

        info.fileName.clear();
        info.sampleState.clear();
        info.overview.clear();
        info.sliceZones.clear();
        info.slotText = recorderName (track) + (recPage ? "" : " (FLEX)");
        info.liveTitle = status.recording ? juce::String ("RECORDING") : status.filled ? juce::String ("READY") : juce::String ("EMPTY");

        if (status.armed)
            info.liveTitle << utf8 (" (ARMED)");

        info.liveLines.clear();

        if (status.filled || status.recording)
            info.liveLines.add (juce::String (seconds, 1) + " s");

        info.liveLines.add ("IN " + value (model::ParamId::RecSource) + " + " + value (model::ParamId::RecSource2)
                            + "  RLEN " + value (model::ParamId::RecLength) + "  " + value (model::ParamId::RecTrig)
                            + "  QREC " + value (model::ParamId::RecQuant));
        info.liveLines.add (recPage ? "Steps: record trigs" : "REC1 rec  REC2 stop  REC3 clear");
    }
}
