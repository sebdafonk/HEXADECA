// Captures du mode « Octatrack behaviour » : pads, grille MIDI, menu, pistes non conformes, choix de la
// machine. Lancement : decatrack_captures <dossier> octa (façade). Écrit aussi ce que les refus laissent.
// Le manuel reprend 41-, 42- et 43- (à copier dans docs/manuel/images) ; les octa-* servent à vérifier.
#pragma once

#include "Bench.h"
#include "hardware/HardwareGeometry.h"
#include "hardware/HardwareOctaGeometry.h"

#include <decatrack/core/model/OctaMode.h>
#include <decatrack/core/session/OctaCompliance.h>

namespace
{
    // Glisser vertical sur une zone (encodeur).
    inline void dragUp (Bench& b, juce::Rectangle<float> zone, float pixels)
    {
        const auto from = zone.getCentre().translated (decatrack::ui::kContentLeft, 0.0f);
        b.view->mouseDown (b.event (*b.view, from, kLeft));
        b.view->mouseDrag (b.event (*b.view, from.translated (0.0f, -pixels), kLeft));
        b.view->mouseUp (b.event (*b.view, from, kLeft));
        pump (400);
    }

    inline const char* machineOfTrack (Bench& b, int track)
    {
        return session::machineName (b.processor.getEngine().project().part (0, 0).track (track).machine);
    }

    inline void runOcta (Bench& b)
    {
        namespace hw = decatrack::ui::hw;

        // Le projet de démonstration mis en conformité : T9 et T10 sans samples ni trigs audio.
        b.edit ([] (model::Project& p)
        {
            for (int t = model::kOctaAudioTracks; t < kNumTracks; ++t) // le kit de démo remplit les 16 pistes
            {
                p.editPart (0, 0).track (t) = {};
                p.editPattern (0, 0).tracks[(size_t) t] = {};
            }

            model::setOctaMode (p, true);
        });
        b.shot ("41-octatrack");

        // Grille : T11 en MIDI, accord C-E-G, quatre trigs ; puis le menu du projet.
        b.edit ([] (model::Project& p)
        {
            for (const int step : { 0, 4, 8, 12 })
                p.editPattern (0, 0).step (10, step).trig = model::TrigType::Sample;

            auto& sound = p.editPart (0, 0).track (10);
            sound.setParam (model::ParamId::MidiNote2, 4.0f);
            sound.setParam (model::ParamId::MidiNote3, 7.0f);
        });
        b.editor->keyPressed (juce::KeyPress ('X', juce::ModifierKeys::shiftModifier, 0));
        pump (400);
        b.click (hw::seqGroup (1));
        b.track (10);
        b.shot ("octa-2-grille-midi");

        pump (300);
        const auto project = hw::kProject.getCentre().translated (decatrack::ui::kContentLeft, 0.0f);
        b.view->mouseDown (b.event (*b.view, project, kLeft));
        b.view->mouseUp (b.event (*b.view, project, kLeft));
        b.save (b.snapshot (1.25f), "octa-3-menu");
        juce::PopupMenu::dismissAllActiveMenus();
        pump (300);

        b.editor->keyPressed (juce::KeyPress ('X', juce::ModifierKeys::shiftModifier, 0));
        pump (400);

        // Quatre pistes non conformes : deux dans la part jouée, une en part 2, une en bank B.
        b.track (0);
        b.edit ([] (model::Project& p)
        {
            p.editPart (0, 0).track (2).machine = model::MachineType::Midi;
            p.editPart (0, 0).track (10).machine = model::MachineType::Flex;
            p.editPart (0, 1).track (4).machine = model::MachineType::Midi;
            p.editPart (1, 0).track (8).machine = model::MachineType::Thru;
        });
        b.click (hw::kOctaBadge);
        b.shot ("42-octatrack-list");

        b.click (hw::octaRow (1)); // T11
        b.click (hw::kOctaGoTo);
        b.shot ("octa-5b-go-to-track", 400);

        // T3 : la page SETUP, encodeur MACH (E). La piste revient en FLEX, puis MIDI est refusé.
        const juce::Rectangle<float> setupTab { hw::kHeader.getCentreX(), hw::kHeader.getY(), 48.0f, hw::kHeader.getHeight() };
        b.track (2);
        b.edit ([] (model::Project& p) { p.editPart (0, 0).track (2).machine = model::MachineType::Flex; });
        b.click (setupTab);
        b.click (hw::kOctaBadge);
        b.click (hw::kOctaDone);
        dragUp (b, hw::knob (4), 400.0f); // vers MIDI
        std::printf ("T3 apres l'encodeur vers MIDI : %s\n", machineOfTrack (b, 2));
        b.click (hw::machineBox (5));    // MIDI, barrée
        std::printf ("T3 apres un clic sur MIDI : %s\n", machineOfTrack (b, 2));
        b.shot ("octa-6-machine-audio", 300);
        b.click (hw::machineBox (2));    // THRU : permise, le choix se ferme
        std::printf ("T3 apres un clic sur THRU : %s\n", machineOfTrack (b, 2));
        b.edit ([] (model::Project& p) { p.editPart (0, 0).track (2).machine = model::MachineType::Flex; });

        // T11 : les machines audio sont barrées.
        b.edit ([] (model::Project& p) { p.editPart (0, 0).track (10).machine = model::MachineType::Midi; });
        b.track (10);
        b.click (setupTab);
        dragUp (b, hw::knob (4), -400.0f); // vers FLEX
        std::printf ("T11 apres l'encodeur vers FLEX : %s\n", machineOfTrack (b, 10));
        b.shot ("43-octatrack-machine", 300);
        b.click (hw::machineBox (0));
        std::printf ("T11 apres un clic sur FLEX : %s\n", machineOfTrack (b, 10));

        // Le mixer en mode, puis en aluminium clair la liste à l'ouverture de l'éditeur.
        b.track (10);
        b.click (hw::kMix);
        b.shot ("octa-8-mix", 400);
        b.click (hw::kMix);
        b.reopen();
        b.shot ("octa-9-reouverture");

        // Export du Set : les pistes remises en conformité, le rapport sur l'écran.
        b.click (hw::kOctaDone);
        b.edit ([] (model::Project& p)
        {
            for (const auto& violation : session::octaViolations (p))
                p.editPart (violation.bank, violation.part).track (violation.track).machine
                    = model::isOctaMidiTrack (violation.track) ? model::MachineType::Midi : model::MachineType::Flex;
        });
        const auto out = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("hexadeca-capture-export");
        out.deleteRecursively();
        out.createDirectory();
        b.editor->startSetExport (out);
        b.shot ("44-octatrack-export", 2500);
        out.deleteRecursively();
    }
}
