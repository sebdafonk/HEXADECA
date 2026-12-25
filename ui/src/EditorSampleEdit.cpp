#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <decatrack/core/render/WavFile.h>
#include <decatrack/core/session/PatternEditing.h>
#include <decatrack/core/session/SampleEdit.h>
#include <decatrack/core/session/SampleSaving.h>
#include <decatrack/core/session/SampleSettingsFile.h>
#include <decatrack/core/session/SlotEditing.h>

// Pages EDIT et FILE de l'éditeur de sample. Une édition ne touche jamais le fichier d'origine : le
// résultat est écrit à côté en nouveau WAV (« nom edit 01.wav »), assigné au slot, et l'annulation
// (Ctrl+Z) remet l'ancien fichier. Si le dossier du sample refuse l'écriture, le fichier va dans
// Documents/DecaTrack/Edits.
namespace decatrack
{
    namespace
    {
        constexpr float kPlus3dB = 1.4125375f, kMinus3dB = 0.70794576f;

        juce::String fileNameOf (const std::string& path)
        {
            return juce::File (juce::String::fromUTF8 (path.c_str())).getFileName();
        }
    }

    bool DecaTrackEditor::writeEdited (const render::MultiChannelBuffer& audio, double rate, const std::string& source,
                                       const char* suffix, std::string& written)
    {
        const auto origin = session::pathFromUtf8 (source);
        auto target = session::freeSiblingPath (origin, suffix);

        if (! session::saveSampleFile (target, audio, rate))
        {
            const auto folder = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("HEXADECA").getChildFile ("Edits");

            if (! folder.createDirectory().wasOk())
                return false;

            target = session::freeSiblingPath (session::pathFromUtf8 (folder.getFullPathName().toStdString()) / origin.filename(), suffix);

            if (! session::saveSampleFile (target, audio, rate))
                return false;
        }

        written = session::utf8FromPath (target);
        return true;
    }

    void DecaTrackEditor::applyEdit (int id)
    {
        model::MachineType machine;
        int slot = -1;

        if (! sliceTarget (machine, slot))
            return;

        if (id == 1) // SELECT ALL
        {
            editFrom = 0.0f;
            editTo = 1.0f;
            return;
        }

        const bool streamed = machine == model::MachineType::Static;
        const std::string file = streamed ? project.staticSample (slot) : project.flexSample (slot);
        double rate = 0.0;
        const auto* decoded = decodedSampleFile (file, rate);

        if (decoded == nullptr || decoded->numFrames() <= 0)
        {
            showMessage ("UNREADABLE FILE");
            return;
        }

        auto audio = *decoded;
        const auto frames = static_cast<double> (audio.numFrames());
        const auto range = session::rangeOf (audio, editFrom, editTo);
        const auto setup = project.sampleSetup (machine, slot);
        auto newSetup = setup;
        render::MultiChannelBuffer result;
        std::string written;

        if (id == 4) // SAVE SELECTION AS SAMPLE : un nouveau fichier, le slot ne change pas
        {
            if (writeEdited (session::extractRange (audio, range), rate, file, "sel", written))
                showMessage ("SAVED " + fileNameOf (written));
            else
                showMessage ("CANNOT WRITE FILE");

            return;
        }

        const bool resized = id == 2 || id == 3;

        if (id == 2) // CROP TO SELECTION
        {
            result = session::extractRange (audio, range);
            newSetup = session::cropSetup (setup, (float) ((double) range.first / frames), (float) ((double) range.last / frames));
        }
        else if (id == 3) // DELETE SELECTION : au début ou à la fin seulement
        {
            session::FrameRange kept;

            if (! session::deleteAtEdge (audio, range, result, kept))
            {
                showMessage ("DELETE: START OR END ONLY");
                return;
            }

            newSetup = session::cropSetup (setup, (float) ((double) kept.first / frames), (float) ((double) kept.last / frames));
        }
        else
        {
            if (id == 5)      session::reverseRange (audio, range);
            else if (id == 6) session::fadeInRange (audio, range);
            else if (id == 7) session::fadeOutRange (audio, range);
            else if (id == 8 && ! session::normaliseRange (audio, range)) { showMessage ("SILENT SELECTION"); return; }
            else if (id == 9)  session::gainRange (audio, range, kPlus3dB);
            else if (id == 10) session::gainRange (audio, range, kMinus3dB);

            result = std::move (audio);
        }

        if (! writeEdited (result, rate, file, "edit", written))
        {
            showMessage ("CANNOT WRITE FILE");
            return;
        }

        processor.editProject ("Edit slot " + std::to_string (slot + 1), [&] (model::Project& p)
        {
            session::setSlotFile (p, streamed, slot, written);
            p.setSampleSetup (machine, slot, newSetup);
        });
        refreshProject();
        refreshSample();

        if (resized)
        {
            editFrom = 0.0f;
            editTo = 1.0f;
            sliceMarker = 0.0f;
            sliceSelected = -1;
            sliceZoom = 1.0f;
            sliceView = 0.0f;
        }

        showMessage ("-> " + fileNameOf (written));
    }

    void DecaTrackEditor::applyFile (int id)
    {
        model::MachineType machine;
        int slot = -1;

        if (! sliceTarget (machine, slot))
            return;

        const bool streamed = machine == model::MachineType::Static;
        const std::string file = streamed ? project.staticSample (slot) : project.flexSample (slot);
        const auto setup = project.sampleSetup (machine, slot);

        if (id == 1) // LOAD NEW SAMPLE
        {
            chooseSlotFile();
        }
        else if (id == 2) // SAVE SAMPLE SETTINGS : le fichier .ot à côté du sample
        {
            const auto bytes = session::encodeSampleSettings (setup, slotStatus.numFrames, sampleSeconds());
            const auto target = session::settingsPathFor (session::pathFromUtf8 (file));
            showMessage (render::writeBinaryFile (target, bytes) ? "SETTINGS SAVED: " + fileNameOf (session::utf8FromPath (target))
                                                                  : juce::String ("CANNOT WRITE FILE"));
        }
        else if (id == 3 || id == 4) // SAVE SAMPLE COPY, SAVE AND ASSIGN SAMPLE
        {
            double rate = 0.0;
            const auto* decoded = decodedSampleFile (file, rate);
            std::string written;

            if (decoded == nullptr)
            {
                showMessage ("UNREADABLE FILE");
                return;
            }

            if (! writeEdited (*decoded, rate, file, "copy", written))
            {
                showMessage ("CANNOT WRITE FILE");
                return;
            }

            // Les réglages suivent la copie (.ot).
            render::writeBinaryFile (session::settingsPathFor (session::pathFromUtf8 (written)),
                                     session::encodeSampleSettings (setup, decoded->numFrames(), session::sampleSeconds (decoded->numFrames(), rate)));

            if (id == 4)
            {
                processor.editProject ("Assign slot " + std::to_string (slot + 1), [&] (model::Project& p)
                {
                    session::setSlotFile (p, streamed, slot, written);
                    p.setSampleSetup (machine, slot, setup);
                });
                refreshProject();
                refreshSample();
            }

            showMessage ((id == 4 ? "ASSIGNED " : "SAVED ") + fileNameOf (written));
        }
        else if (id == 5) // CLEAR SLOT
        {
            clearCurrentSlot();
            setStepMode (StepMode::Trig); // plus de sample : l'éditeur se ferme
        }
        else if (id == 6) // REVERT TO SAVED FILE : les réglages enregistrés (.ot), sinon ceux d'un sample neuf
        {
            const auto saved = session::initialSampleSetup (file);
            editSlices ([&] (model::SampleSetup& s) { s = saved; }, 0);
            showMessage ("SETTINGS REVERTED");
        }
    }
}
