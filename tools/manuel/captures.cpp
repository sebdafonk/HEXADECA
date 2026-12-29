// Captures d'écran du manuel (docs/manuel/images) : le vrai éditeur, piloté par des clics simulés et
// dessiné hors écran. Construction et lancement : voir tools/manuel/CMakeLists.txt.
#include "Bench.h"
#include "BrowserShots.h"
#include "OctaShots.h"
#include "TrackShots.h"
#include "UserSettings.h"
#include "hardware/HardwareGeometry.h"

#include <decatrack/core/session/FxMapping.h>

namespace
{
    // T10 en machine MIDI : accord C-E-G, arpégiateur UP sur 2 octaves, pitch bend et deux CC (CC1 : numéro 74).
    void setUpMidiTrack (model::Project& p)
    {
        using model::ParamId;
        auto& sound = p.editPart (0, 0).track (9);
        sound.machine = model::MachineType::Midi;
        sound.setParam (ParamId::MidiNote2, 4.0f);
        sound.setParam (ParamId::MidiNote3, 7.0f);
        sound.setParam (ParamId::ArpMode, static_cast<float> (model::ArpModeType::Up));
        sound.setParam (ParamId::ArpRange, 2.0f);
        sound.setParam (ParamId::ArpLength, 12.0f);
        sound.setParam (ParamId::ArpMask, static_cast<float> (0xFFFF & ~(1 << 3) & ~(1 << 7)));
        sound.setParam (model::arpStepParam (1), 7.0f);
        sound.setParam (model::arpStepParam (5), -5.0f);
        sound.setParam (model::arpStepParam (9), 12.0f);
        sound.setParam (ParamId::MidiPitchBend, 64.0f);
        sound.setParam (ParamId::MidiCc1, 90.0f);
        sound.setParam (ParamId::MidiCcNum1, 74.0f);
        sound.setParam (model::midiCtrlParam (3), 30.0f);
    }

    void run (Bench& b)
    {
        namespace hw = decatrack::ui::hw;
        using juce::KeyPress;
        const auto pageKey = [&] (int i) { b.click (hw::pageKeyRect (i)); };
        const auto escape = [&] { b.key (KeyPress::escapeKey); };
        const auto modeStep = [&] { b.editor->keyPressed (KeyPress (KeyPress::rightKey, juce::ModifierKeys::shiftModifier, 0)); pump (200); };
        const juce::Rectangle<float> footerNext { hw::kFooter.getX() + 188.0f, hw::kFooter.getY(), 22.0f, hw::kFooter.getHeight() };
        const juce::Rectangle<float> footerLate { hw::kFooter.getX() + 328.0f, hw::kFooter.getY(), 22.0f, hw::kFooter.getHeight() };

        b.overview();
        b.shot ("02-src", 100);

        // Lecture : pas joué et vu-mètres.
        juce::AudioBuffer<float> audio (b.processor.getTotalNumOutputChannels(), 512);
        juce::MidiBuffer midi;
        b.processor.setInternalPlaying (true);

        for (int i = 0; i < 50; ++i) // environ 0,53 s : pas 5
        {
            audio.clear();
            midi.clear();
            b.processor.processBlock (audio, midi);
        }

        b.shot ("03-lecture", 120);
        b.processor.setInternalPlaying (false);
        audio.clear();
        b.processor.processBlock (audio, midi);
        pump (2000);

        // Page AMP (enveloppe), puis le filtre dans FX1 : T4.
        b.edit ([] (model::Project& p)
        {
            auto& sound = p.editPart (0, 0).track (3);
            sound.setParam (model::ParamId::FilterType, 1.0f);
            sound.setParam (model::ParamId::FilterFreq, 900.0f);
            sound.setParam (model::ParamId::FilterReso, 0.55f);
        });
        b.track (3);
        pageKey (1);
        b.shot ("04-amp");
        pageKey (3);
        b.shot ("20-filtre");
        pageKey (1);

        // P-lock : T4, pas 4 ; puis condition et micro-timing sur T3, pas 7.
        b.click (hw::kRecord);
        b.cell (3, 3, kRight);
        b.shot ("05-plock");
        const int kCtrlRight = kRight | juce::ModifierKeys::ctrlModifier;
        b.cell (3, 7, kCtrlRight); // plusieurs pas : les p-locks vont à tous
        b.cell (3, 11, kCtrlRight);
        b.shot ("21-multi");
        escape();
        b.cell (2, 6, kRight);

        for (int i = 0; i < 18; ++i) // jusqu'à 50 %
            b.click (footerNext);

        for (int i = 0; i < 3; ++i)
            b.click (footerLate);

        b.shot ("06-condition");
        escape();

        b.track (3);
        pageKey (2);
        pageKey (2); // LFO1
        b.shot ("07-lfo");

        b.edit ([] (model::Project& p)
        {
            p.editPart (0, 0).track (3).setParam (model::ParamId::FilterType, 0.0f);
            session::setFxType (p.editPart (0, 0).track (3), 0, 1.0f);
            session::setFxType (p.editPart (0, 0).track (3), 1, 2.0f);
        });
        pageKey (3);
        b.shot ("08-fx");

        // Scène 3 sur le côté A : les pads montrent les scènes.
        pageKey (1);
        b.click (hw::kSceneA);
        b.click (hw::pad (2));
        b.shot ("09-scene");
        b.click (hw::kSceneA);

        b.click (hw::kRecord); // REC éteint
        b.click (hw::kChromKey);
        b.shot ("10-chrom");
        escape();

        modeStep(), modeStep(), modeStep(); // TRIG > CHROM > SLICE > SLOT
        b.shot ("18-slot");
        escape();

        b.click (hw::kFreeze); // Freeze : les pads sont les vitesses de la boucle
        b.shot ("11-freeze");
        b.click (hw::kFreeze);

        b.click (hw::kChainKey); // A01, A02, A01
        b.click (hw::pad (0)), b.click (hw::pad (1)), b.click (hw::pad (0));
        b.shot ("12-chaine");
        escape();
        b.click (hw::kChainKey, kLeft | kShift);

        b.track (8); // trigs d'enregistrement : Maj + REC1
        b.click (hw::recKey (0), kLeft | kShift);
        b.click (hw::kRecord);
        b.cell (0, 0);
        b.cell (0, 8);
        b.shot ("13-rec");
        b.click (hw::kRecord);
        pageKey (0);

        // Looper : T10 en Pickup, le temps de la capture.
        b.edit ([] (model::Project& p) { p.editPart (0, 0).track (9).machine = model::MachineType::Pickup; });
        b.track (9);
        b.shot ("19-pickup");
        b.edit ([] (model::Project& p) { p.editPart (0, 0).track (9).machine = model::MachineType::Flex; });

        // Machine MIDI : T10, accord C-E-G, arpégiateur UP sur 2 octaves, pitch bend et CC1 (numéro 74).
        b.edit (setUpMidiTrack);
        b.track (9);
        pageKey (0);
        b.shot ("34-midi-note");
        pageKey (1);
        b.shot ("35-midi-arp");
        pageKey (3);
        b.shot ("36-midi-ctrl");
        b.edit ([] (model::Project& p) { p.editPart (0, 0).track (9).machine = model::MachineType::Flex; });
        pageKey (0);

        b.click (hw::kMix);
        b.shot ("16-mixer");
        b.click (hw::kMix);

        // Menus : part (clic droit sur sa touche), SKIN, projet. Capturés sans rendre la main : un menu se ferme
        // dès que la boucle de messages tourne, la fenêtre n'étant pas au premier plan.
        const auto menu = [&] (juce::Rectangle<float> zone, int flags, const char* name)
        {
            pump (2300);
            const auto pos = zone.getCentre().translated (decatrack::ui::kContentLeft, 0.0f);
            b.view->mouseDown (b.event (*b.view, pos, flags));
            b.view->mouseUp (b.event (*b.view, pos, flags));
            b.save (b.snapshot (1.0f), name);
            juce::PopupMenu::dismissAllActiveMenus();
        };

        menu (hw::kPartKey, kRight, "22-menu-part");
        menu (hw::kSkin, kLeft, "23-menu-skin");
        menu (hw::kProject, kLeft, "17-menu-projet");

        // Slots : la liste de la piste 1, dans le grand écran.
        b.track (0);
        pageKey (0);
        b.click (juce::Rectangle<float> { hw::kGraph.getRight() - 174.0f, hw::kGraph.getY() - 2.0f, 54.0f, 17.0f });
        b.shot ("15-slots", 300);
    }

    // Façade matérielle (seconde interface) : quelques états, pour la documentation et la vérification.
    void runHardware (Bench& b)
    {
        namespace hw = decatrack::ui::hw;

        const auto click = [&] (juce::Rectangle<float> zone, int flags = kLeft)
        {
            const auto pos = zone.getCentre().translated (decatrack::ui::kContentLeft, 0.0f);
            b.view->mouseDown (b.event (*b.view, pos, flags));
            b.view->mouseUp (b.event (*b.view, pos, flags));
            pump (150);
        };
        const auto pageKey = [&] (int i) { click (hw::pageKeyRect (i)); };

        b.shot ("facade-01-src", 200);

        juce::AudioBuffer<float> audio (b.processor.getTotalNumOutputChannels(), 512);
        juce::MidiBuffer midi;
        b.processor.setInternalPlaying (true);

        for (int i = 0; i < 50; ++i)
        {
            audio.clear();
            midi.clear();
            b.processor.processBlock (audio, midi);
        }

        b.shot ("facade-02-lecture", 120);
        b.processor.setInternalPlaying (false);
        audio.clear();
        b.processor.processBlock (audio, midi);
        pump (2000);

        click (hw::stripCell (3));
        pageKey (1);               // AMP
        const auto record = hw::kRecord;
        click (record);            // REC : les pads deviennent des pas
        click (hw::pad (3), kRight); // pas 4 sélectionné : p-locks
        const auto from = hw::knob (4).getCentre().translated (decatrack::ui::kContentLeft, 0.0f); // GATE verrouillé sur le pas
        b.view->mouseDown (b.event (*b.view, from, kLeft));
        b.view->mouseDrag (b.event (*b.view, from.translated (0.0f, -60.0f), kLeft));
        b.view->mouseUp (b.event (*b.view, from, kLeft));
        b.shot ("facade-03-plock", 2300);
        click (hw::pad (3), kRight);

        pageKey (2);
        pageKey (2);               // LFO1
        b.shot ("facade-04-lfo");
        pageKey (3);               // FX1
        b.shot ("facade-05-fx");

        pageKey (1);
        click (hw::kSceneA);
        click (hw::pad (2));
        b.shot ("facade-06-scene", 2300);
        click (hw::kSceneA);

        click (record);                              // REC éteint : les pads jouent
        click (hw::kChromKey);
        b.shot ("facade-07-chrom", 2300);
        click (hw::kModeKey);

        // PROJECT, clic droit : menu Interface. Capturé sans rendre la main, sinon il se ferme.
        const auto project = hw::kProject.getCentre().translated (decatrack::ui::kContentLeft, 0.0f);
        b.view->mouseDown (b.event (*b.view, project, kRight));
        b.view->mouseUp (b.event (*b.view, project, kRight));
        b.save (b.snapshot (1.0f).getClippedImage ({ 0, 0, 900, 700 }), "facade-08-menu");
        juce::PopupMenu::dismissAllActiveMenus();

        pump (300);
        click (hw::kMix), b.shot ("facade-09-mix", 200), click (hw::kMix);

        pageKey (0); // SRC
        click ({ hw::kGraph.getRight() - 174.0f, hw::kGraph.getY() - 2.0f, 54.0f, 17.0f }); // SLOTS
        b.shot ("facade-10-slots", 300);
        pageKey (0);
        click ({ hw::kGraph.getRight() - 54.0f, hw::kGraph.getY() - 2.0f, 54.0f, 17.0f }); // EDIT
        b.shot ("facade-11-editor", 400);
        pageKey (0), click (record), click (hw::pad (0), kRight);
        b.shot ("facade-12-step", 2300);

        // BANK puis PTN pendant la lecture : le pattern choisi attend, NEXT clignote.
        const auto play = [&]
        {
            for (int i = 0; i < 20; ++i)
            {
                audio.clear();
                midi.clear();
                b.processor.processBlock (audio, midi);
            }
        };

        click (record);
        b.processor.setInternalPlaying (true);
        play();
        click (hw::kBankKey), click (hw::pad (1));
        b.shot ("facade-13-bank", 300);
        click (hw::kPtnKey);
        b.shot ("facade-14-ptn", 300);
        click (hw::pad (2));
        play();
        b.shot ("facade-15-next", 200);
        b.processor.setInternalPlaying (false);

        // Machine MIDI sur T10 : NOTE, ARP et ses pas, CTRL1.
        b.edit (setUpMidiTrack);
        b.track (9);
        pageKey (0);
        pageKey (0);               // la page SRC était déjà celle de la touche : le premier appui ouvre NOTE SETUP
        b.shot ("facade-16-midi-note", 200);
        pageKey (1);
        b.shot ("facade-17-midi-arp", 200);
        pageKey (1);               // ARP SETUP : les pas
        b.shot ("facade-18-midi-pas", 200);
        pageKey (3);
        b.shot ("facade-19-midi-ctrl", 200);
    }
}

int main (int argc, char* argv[])
{
    if (argc < 2)
    {
        std::printf ("usage : decatrack_captures <dossier de sortie>\n");
        return 1;
    }

    const juce::ScopedJuceInitialiser_GUI juce;
    const auto folder = juce::File::getCurrentWorkingDirectory().getChildFile (juce::String::fromUTF8 (argv[1]));

    if (! folder.createDirectory())
    {
        std::printf ("dossier impossible a creer\n");
        return 1;
    }

    juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_VST3);
    // « facade » : la seconde interface. « octa » : le mode Octatrack (façade). Le réglage de la machine est
    // remis ensuite.
    const bool octa = argc > 2 && juce::String (argv[2]) == "octa";
    const bool hardware = octa || (argc > 2 && juce::String (argv[2]).startsWith ("facade"));
    const bool tracks = argc > 2 && juce::String (argv[2]).endsWith ("pistes"); // « pistes », « facade-pistes »
    const bool browsing = argc > 2 && juce::String (argv[2]).endsWith ("navigateur"); // « navigateur », « facade-navigateur »
    UserSettings settings;
    const bool previous = settings.startOnGrid();
    const int previousWidth = settings.editorWidth(); // l'éditeur capturé écrit la sienne en se fermant
    settings.setStartOnGrid (! hardware);
    // Troisième argument « clair » : aluminium clair (menu SKIN) ; sinon sombre, quel que soit le réglage de la machine.
    const bool previousLight = settings.lightMetal();
    settings.setLightMetal (argc > 3 && juce::String (argv[3]) == "clair");
    int result = 1;

    {
        Bench bench (folder);

        if (bench.editor != nullptr && bench.view != nullptr)
        {
            if (octa)
                runOcta (bench);
            else if (browsing)
                runBrowser (bench, hardware);
            else if (tracks)
                runTracks (bench, hardware);
            else if (hardware)
                runHardware (bench);
            else
                run (bench);

            pump (200);
            result = 0;
        }
    }

    settings.setStartOnGrid (previous);
    settings.setEditorWidth (previousWidth);
    settings.setLightMetal (previousLight);
    return result;
}
