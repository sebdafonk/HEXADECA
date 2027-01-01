// Vérifie l'Akai Fire sans appareil : le vrai éditeur, piloté par des messages du Fire, et les images de la
// documentation faites à partir des couleurs et de l'écran réellement calculés.
// Construction : cmake -DDECATRACK_BUILD_FIRE_CHECK=ON, puis decatrack_fire_check <dossier des images>.
#include "PluginEditor.h"
#include "hardware/HardwareView.h"
#include "PluginProcessor.h"

#include <cstdio>

using namespace decatrack;
namespace fire = decatrack::fire;

namespace
{
    int checks = 0, failures = 0;

#define CHECK(x) do { ++checks; if (! (x)) { ++failures; std::printf ("ECHEC %d  %s\n", __LINE__, #x); } } while (0)

    void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

    struct Rig
    {
        DecaTrackProcessor processor;
        std::unique_ptr<juce::AudioProcessorEditor> base;
        DecaTrackEditor* editor = nullptr;

        Rig()
        {
            processor.prepareToPlay (48000.0, 512);
            base.reset (processor.createEditor());
            editor = dynamic_cast<DecaTrackEditor*> (base.get());
            editor->setSize (static_cast<int> (ui::kBaseWidth), static_cast<int> (ui::kBaseHeight));
            pump (3000); // kit de démo chargé
        }

        ui::HardwareView& view() { return editor->hardware(); }

        void paint()
        {
            pump (80);
            editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        }

        fire::Frame frame() { paint(); return view().fireFrame(); }
        fire::Screen screen() { paint(); return view().fireScreen(); }

        void press (int note) { view().fireMessage (juce::MidiMessage::noteOn (1, note, static_cast<juce::uint8> (100))); }
        void release (int note) { view().fireMessage (juce::MidiMessage::noteOff (1, note)); }
        void tap (int note) { press (note); pump (40); release (note); pump (60); }
        void turn (int cc, int delta) { view().fireMessage (juce::MidiMessage::controllerEvent (1, cc, delta < 0 ? 128 + delta : delta)); pump (60); }

        model::Project project()
        {
            model::Project copy;
            processor.editProject ("lecture", [&] (model::Project& p) { copy = p; });
            return copy;
        }
    };

    int left (int row, int column) { return 54 + row * 16 + column; }
    int pad (int i) { return left (2 + i / 8, i % 8); }
    int right (int row, int column) { return left (row, 8 + column); }
    int sum (fire::Rgb c) { return c.r + c.g + c.b; }
    const fire::Rgb& at (const fire::Frame& f, int note) { return f[static_cast<std::size_t> (note - 54)]; }

    void writePng (const juce::Image& image, const juce::File& file)
    {
        file.deleteFile();
        juce::FileOutputStream out (file);
        juce::PNGImageFormat png;
        CHECK (out.openedOk() && png.writeImageToStream (image, out));
    }

    void padImage (Rig& rig, const juce::File& folder, const char* name, const juce::String& title)
    {
        pump (2500); // le message de la dernière action s'efface
        const auto frame = rig.frame();
        juce::Image image (juce::Image::ARGB, 1150, 330, true);
        {
            juce::Graphics g (image);
            g.fillAll (juce::Colour (0xff121316));
            g.setColour (juce::Colours::white);
            g.setFont (juce::Font (juce::FontOptions (19.0f, juce::Font::bold)));
            g.drawText ("HEXADECA on the Akai Fire: " + title, 24, 14, 900, 26, juce::Justification::left);
            g.setFont (juce::Font (juce::FontOptions (12.0f, juce::Font::bold)));

            for (int i = 0; i < fire::kPads; ++i)
            {
                const auto c = frame[static_cast<std::size_t> (i)];
                const auto level = [] (int v) { return static_cast<juce::uint8> (juce::roundToInt (255.0f * std::pow (static_cast<float> (v) / 127.0f, 1.0f / 2.2f))); };
                const bool dark = c == fire::Rgb {};
                const auto fill = dark ? juce::Colour (0xff26272b) : juce::Colour (level (c.r), level (c.g), level (c.b));
                const juce::Rectangle<float> r (24.0f + 68.0f * static_cast<float> (i % 16) + (i % 16 >= 8 ? 14.0f : 0.0f),
                                                52.0f + 66.0f * static_cast<float> (i / 16), 62.0f, 60.0f);
                g.setColour (fill);
                g.fillRoundedRectangle (r, 6.0f);
                g.setColour (fill.getPerceivedBrightness() > 0.6f ? juce::Colours::black : juce::Colours::white.withAlpha (dark ? 0.5f : 1.0f));
                g.drawFittedText (rig.view().fireLabel (i), r.reduced (3.0f).toNearestInt(), juce::Justification::centred, 2, 0.7f);
            }
        }
        writePng (image, folder.getChildFile ("fire-" + juce::String (name) + ".png"));
    }

    void screenImage (Rig& rig, const juce::File& folder, const char* name)
    {
        const auto screen = rig.screen();
        juce::Image image (juce::Image::ARGB, 128 * 4 + 24, 64 * 4 + 24, true);
        {
            juce::Graphics g (image);
            g.fillAll (juce::Colour (0xff121316));
            g.setColour (juce::Colour (0xff7fd7ff));

            for (int y = 0; y < 64; ++y)
                for (int x = 0; x < 128; ++x)
                    if (screen.at (x, y))
                        g.fillRect (12 + x * 4, 12 + y * 4, 4, 4);
        }
        writePng (image, folder.getChildFile ("fire-screen-" + juce::String (name) + ".png"));
    }
}

int main (int argc, char* argv[])
{
    if (argc < 2)
    {
        std::printf ("usage : decatrack_fire_check <dossier des images>\n");
        return 1;
    }

    const juce::ScopedJuceInitialiser_GUI gui;
    const auto folder = juce::File::getCurrentWorkingDirectory().getChildFile (juce::String::fromUTF8 (argv[1]));
    folder.createDirectory();
    juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_VST3);

    auto rig = std::make_unique<Rig>();
    auto& r = *rig;
    CHECK (! r.view().fireEnabled());

    // Pistes : la choisie brille ; en choisir une autre depuis le Fire.
    auto f = r.frame();
    CHECK (sum (at (f, left (0, 0))) > sum (at (f, left (0, 1))));
    CHECK (sum (at (f, left (0, 1))) > 0);
    r.tap (left (0, 3));
    f = r.frame();
    CHECK (sum (at (f, left (0, 3))) > sum (at (f, left (0, 0))));

    // Maj + piste : mute, comme Maj + clic. ALT : solo.
    r.press (fire::shiftKey);
    r.tap (left (0, 1));
    r.release (fire::shiftKey);
    CHECK (r.project().trackMix (1).mute);
    f = r.frame();
    CHECK (at (f, left (0, 1)).r > at (f, left (0, 1)).g);
    r.press (fire::shiftKey);
    r.tap (left (0, 1));
    r.release (fire::shiftKey);
    CHECK (! r.project().trackMix (1).mute);
    r.press (fire::altKey);
    r.tap (left (0, 1));
    r.release (fire::altKey);
    CHECK (r.project().trackMix (1).solo);
    r.press (fire::altKey);
    r.tap (left (0, 1));
    r.release (fire::altKey);

    // Touches de page : SRC, puis AMP.
    r.tap (right (1, 0));
    const auto src = r.frame();
    r.tap (right (1, 1));
    const auto amp = r.frame();
    CHECK (sum (at (amp, right (1, 1))) > sum (at (src, right (1, 1))));
    const auto ampScreen = r.screen();
    r.tap (right (1, 0));
    CHECK (! (r.screen() == ampScreen));

    // Encodeurs : A sur la piste choisie, puis le niveau de piste (MODE), puis le tempo.
    r.tap (right (1, 1));
    const auto before = r.screen();
    r.turn (16, 30);
    CHECK (! (r.screen() == before));
    r.turn (16, -30);
    r.tap (fire::modeKey);
    const float level = r.project().trackMix (3).levelDb;
    r.turn (18, -20);
    CHECK (r.project().trackMix (3).levelDb < level);
    r.turn (18, 20);
    r.tap (fire::modeKey);
    r.paint();
    const auto tempoScreen = r.screen();
    r.turn (118, 3);
    CHECK (! (r.screen() == tempoScreen));
    r.turn (118, -3);
    r.tap (right (1, 0));

    // Touche ronde : les pads posent des pas.
    pump (2000);
    const auto tracks = r.frame();
    r.tap (fire::rec);
    const auto steps = r.frame();
    CHECK (! (steps == tracks));
    int empty = 0;
    const auto trigs = [&] (int step) { const auto p = r.project(); return p.pattern (0, 0).step (3, step).hasTrig(); };

    while (empty < 15 && trigs (empty))
        ++empty;

    CHECK (! trigs (empty));
    r.tap (pad (empty));
    CHECK (trigs (empty));
    f = r.frame();
    CHECK (sum (at (f, pad (empty))) > sum (at (steps, pad (empty))));
    r.tap (pad (empty));
    CHECK (! trigs (empty));
    // ALT + pad : choisir le pas (clic droit), blanc sur le Fire.
    r.press (fire::altKey);
    r.tap (pad (empty));
    r.release (fire::altKey);
    f = r.frame();
    CHECK (at (f, pad (empty)) == fire::kWhite);
    r.press (fire::altKey);
    r.tap (pad (empty));
    r.release (fire::altKey);
    r.tap (fire::rec);

    // Lecture.
    r.tap (fire::play);
    juce::AudioBuffer<float> audio (r.processor.getTotalNumOutputChannels(), 512);
    juce::MidiBuffer midi;

    for (int i = 0; i < 40; ++i)
    {
        audio.clear();
        midi.clear();
        r.processor.processBlock (audio, midi);
    }

    pump (300);
    const auto playing = r.screen();
    screenImage (r, folder, "playing");
    r.tap (fire::stop);
    audio.clear();
    r.processor.processBlock (audio, midi);
    pump (2500);
    CHECK (! (r.screen() == playing));

    // MUTE/SOLO (SHIFT : solo), métronome (SHIFT + PATTERN/SONG), GRID : les pages de la piste.
    r.tap (left (0, 0));
    r.tap (36);
    CHECK (r.view().fireLamps().tracks[0] == 2);
    r.tap (36);
    CHECK (r.view().fireLamps().tracks[0] == 1);
    r.press (fire::shiftKey);
    CHECK (r.view().fireLamps().shift);
    r.tap (37);
    r.release (fire::shiftKey);
    CHECK (r.view().fireLamps().tracks[1] == 3);
    r.press (fire::shiftKey);
    r.tap (37);
    r.release (fire::shiftKey);
    CHECK (r.view().fireLamps().tracks[1] == 1);

    const bool click = r.processor.metronomeOn();
    r.tap (fire::patSong);
    CHECK (r.processor.metronomeOn() == click);
    r.tap (fire::patSong); // referme le choix du pattern
    r.press (fire::shiftKey);
    r.tap (fire::patSong);
    r.release (fire::shiftKey);
    CHECK (r.processor.metronomeOn() != click);
    CHECK (r.view().fireLamps().metronome == r.processor.metronomeOn());
    r.press (fire::shiftKey);
    r.tap (fire::patSong);
    r.release (fire::shiftKey);

    pump (2500);
    const auto first = r.screen();
    r.tap (fire::gridRight);
    pump (2500);
    const auto second = r.screen();
    CHECK (! (second == first));
    r.tap (fire::gridLeft);
    pump (2500);
    CHECK (r.screen() == first);
    r.tap (fire::gridLeft); // depuis la première page, on passe à la dernière
    pump (2500);
    CHECK (! (r.screen() == first));
    r.tap (fire::gridRight);

    // AKAI FIRE HELP : le schéma par-dessus l'éditeur, qu'un clic ferme.
    pump (2500);
    r.view().showFireHelp();
    r.paint();
    {
        const auto picture = r.editor->createComponentSnapshot (r.editor->getLocalBounds(), true, 1.0f);
        writePng (picture, folder.getChildFile ("fire-help.png"));
        auto* help = r.editor->findChildWithID ("fireHelp");
        CHECK (help != nullptr && help->isVisible() && help->getBounds() == r.editor->getLocalBounds());
        if (help != nullptr)
            help->setVisible (false);
    }

    // Messages inconnus : sans effet.
    const auto quiet = r.frame();
    r.tap (1);
    r.tap (127);
    r.turn (5, 1);
    CHECK (r.frame() == quiet);

    // Option activée sans appareil : elle cherche le port et ne trouve rien.
    r.view().setFire (true, false);
    pump (3500);
    r.view().setFire (false, false);

    // Les images, mode par mode.
    r.tap (right (1, 0));
    padImage (r, folder, "tracks", "TRACKS");
    screenImage (r, folder, "tracks");
    r.tap (right (1, 1));
    screenImage (r, folder, "amp");
    r.tap (right (1, 0));
    r.tap (fire::rec);
    padImage (r, folder, "steps", "grid rec, steps");
    r.press (fire::altKey);
    r.tap (pad (0));
    r.release (fire::altKey);
    r.turn (16, 10);
    screenImage (r, folder, "step-lock");
    r.turn (16, -10);
    r.press (fire::altKey);
    r.tap (pad (0));
    r.release (fire::altKey);
    r.tap (fire::rec);
    r.tap (right (3, 6));
    padImage (r, folder, "chrom", "CHROM");
    r.tap (fire::drumKey);
    r.tap (right (3, 5));
    r.tap (right (3, 5));
    r.tap (right (3, 5));
    padImage (r, folder, "slice", "SLICE");
    r.tap (right (3, 5));
    padImage (r, folder, "slot", "SLOT");
    r.tap (fire::drumKey);
    r.tap (right (3, 2));
    padImage (r, folder, "freeze", "FREEZE");
    r.tap (right (3, 2));
    r.tap (right (3, 0));
    padImage (r, folder, "scenes", "scenes (A)");
    r.tap (right (3, 0));
    r.tap (right (2, 1));
    padImage (r, folder, "patterns", "PTN");
    r.tap (right (2, 1));
    r.tap (fire::drumKey);
    r.tap (right (2, 0));
    padImage (r, folder, "banks", "BANK");
    r.tap (fire::drumKey);
    r.tap (right (2, 3));
    padImage (r, folder, "chain", "CHAIN");
    r.tap (fire::drumKey);

    rig.reset();
    std::printf ("%d controles, %d echecs\n", checks, failures);
    return failures != 0 ? 1 : 0;
}
