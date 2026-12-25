#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <decatrack/core/sample/AudioFileFormat.h>
#include <decatrack/core/sample/ByteSource.h>
#include <decatrack/core/session/PatternEditing.h>
#include <decatrack/core/session/SliceEditing.h>

// Menu de l'éditeur de slices : ajout, suppression, boucle, envers, normalisation, grilles (calées
// ou non sur les passages par zéro) et verrous automatiques des trigs de la piste.
namespace decatrack
{
    namespace
    {
        constexpr int kGrids[] = { 2, 3, 4, 6, 8, 12, 16, 24, 32, 48, 64 };
        constexpr int kGridItem = 100, kZeroGridItem = 200;

        // Fichier décodé entier (analyse : passages par zéro, crête). false : illisible.
        bool decode (const std::string& path, render::MultiChannelBuffer& audio, double& sampleRate)
        {
            sample::FileByteSource source (session::pathFromUtf8 (path));

            if (! source.isOpen())
                return false;

            const auto info = sample::decodeAudioFile (source, audio);
            sampleRate = info.sampleRate;
            return info.valid;
        }
    }

    void DecaTrackEditor::showSliceMenu()
    {
        model::MachineType machine;
        int slot = -1;

        if (! sliceTarget (machine, slot))
            return;

        const auto setup = session::withFreeSlices (project.sampleSetup (machine, slot));
        const bool selected = sliceSelected >= 0 && sliceSelected < (int) setup.points.size();
        const auto slice = selected ? setup.points[(size_t) sliceSelected] : model::Slice {};
        const bool flex = machine == model::MachineType::Flex;

        juce::PopupMenu grid, zeroGrid;

        for (const int count : kGrids)
        {
            grid.addItem (kGridItem + count, juce::String (count) + " slices");
            zeroGrid.addItem (kZeroGridItem + count, juce::String (count) + " slices");
        }

        juce::PopupMenu menu;
        menu.addItem (1, "Add slice at marker", session::sliceAt (setup, sliceMarker) < 0);
        menu.addItem (4, "Delete slice", selected);
        menu.addItem (2, "Set loop point at marker",
                      selected && flex && sliceMarker > slice.start && sliceMarker < slice.end);
        menu.addItem (3, "Remove loop point", selected && slice.loop >= 0.0f);
        menu.addItem (5, "Reverse slice", selected && flex, selected && slice.reverse);
        menu.addItem (6, "Normalize slice", selected, selected && slice.gain != 1.0f);
        menu.addItem (7, "Delete all slices", ! setup.points.empty());
        menu.addSeparator();
        menu.addSubMenu ("Create grid", grid);
        menu.addSubMenu ("Create grid snapped to zero crossings", zeroGrid);
        menu.addSeparator();
        menu.addItem (8, "Lock slices in order (track trigs)", ! setup.points.empty());
        menu.addItem (9, "Lock slices randomly", ! setup.points.empty());

        juce::Component::SafePointer<DecaTrackEditor> safe (this);
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe] (int result)
        {
            if (safe != nullptr && result > 0)
                safe->applySliceMenu (result);
        });
    }

    void DecaTrackEditor::applySliceMenu (int item)
    {
        model::MachineType machine;
        int slot = -1;

        if (! sliceTarget (machine, slot))
            return;

        const auto current = session::withFreeSlices (project.sampleSetup (machine, slot));
        const bool selected = sliceSelected >= 0 && sliceSelected < (int) current.points.size();
        const auto& file = machine == model::MachineType::Static ? project.staticSample (slot) : project.flexSample (slot);

        if (item == 8 || item == 9)
        {
            const auto ref = editRef();
            const int track = selectedTrack;
            const int count = (int) current.points.size();
            const auto seed = (std::uint32_t) juce::Time::getMillisecondCounter();
            int locked = 0;

            processor.editProject ("Slice locks", [&] (model::Project& p)
            {
                locked = item == 8 ? session::lockSlicesInOrder (p, ref, track, count)
                                   : session::lockSlicesRandomly (p, ref, track, count, seed);
            });
            refreshProject();
            showMessage (juce::String (locked) + " TRIG(S) LOCKED");
        }
        else if (item > kGridItem) // grille, calée ou non sur les passages par zéro
        {
            const bool zero = item > kZeroGridItem;
            const int count = item - (zero ? kZeroGridItem : kGridItem);
            render::MultiChannelBuffer audio;
            double rate = 0.0;

            if (zero && ! decode (file, audio, rate))
            {
                showMessage ("UNREADABLE FILE");
                return;
            }

            editSlices ([&] (model::SampleSetup& s)
            {
                session::createSliceGrid (s, count);

                if (zero)
                    session::alignSlicesToZeroCrossings (s, audio, (std::int64_t) (rate * 0.005)); // 5 ms
            }, 0);
            selectSlice (0);
        }
        else if (item == 1)
        {
            editSlices ([&] (model::SampleSetup& s) { session::addSlice (s, sliceMarker); }, 0);
            moveSliceMarker (sliceMarker);
        }
        else if (item == 7)
        {
            editSlices ([] (model::SampleSetup& s) { session::deleteAllSlices (s); }, 0);
            sliceSelected = -1;
        }
        else if (selected && item == 6) // normaliser, ou revenir au niveau d'origine
        {
            const auto slice = current.points[(size_t) sliceSelected];
            float gain = 1.0f;

            if (slice.gain == 1.0f)
            {
                render::MultiChannelBuffer audio;
                double rate = 0.0;

                if (! decode (file, audio, rate))
                {
                    showMessage ("UNREADABLE FILE");
                    return;
                }

                gain = session::normaliseGain (audio, slice.start, slice.end);
            }

            editSlices ([&] (model::SampleSetup& s) { session::setSliceGain (s, sliceSelected, gain); }, 0);
            showMessage ("GAIN x" + juce::String (gain, 2));
        }
        else if (selected)
        {
            editSlices ([&] (model::SampleSetup& s)
            {
                if (item == 4)      session::deleteSlice (s, sliceSelected);
                else if (item == 2) session::setSliceLoop (s, sliceSelected, sliceMarker);
                else if (item == 3) session::setSliceLoop (s, sliceSelected, -1.0f);
                else if (item == 5) session::toggleSliceReverse (s, sliceSelected);
            }, 0);

            if (item == 4)
                moveSliceMarker (sliceMarker);
        }

        repaint();
    }
}
