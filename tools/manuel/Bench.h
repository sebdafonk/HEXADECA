// Banc des captures du manuel : le vrai éditeur, piloté par des clics simulés et dessiné hors écran.
#pragma once

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "hardware/HardwareGeometry.h"

#include <cstdio>
#include <functional>
#include <memory>

using namespace decatrack;

namespace
{
    // Fait tourner la boucle de messages (timers de l'éditeur, chargement des samples).
    void pump (int ms)
    {
        const auto end = GetTickCount64() + (ULONGLONG) ms;

        while (GetTickCount64() < end)
        {
            MSG msg;

            while (PeekMessage (&msg, nullptr, 0, 0, PM_REMOVE))
            {
                TranslateMessage (&msg);
                DispatchMessage (&msg);
            }

            Sleep (5);
        }
    }

    constexpr int kLeft = juce::ModifierKeys::leftButtonModifier;
    constexpr int kRight = juce::ModifierKeys::rightButtonModifier;
    constexpr int kShift = juce::ModifierKeys::shiftModifier;

    // Positions : HardwareGeometry.h ; l'éditeur est capturé à l'échelle 1,25.
    struct Bench
    {
        DecaTrackProcessor processor;
        std::unique_ptr<juce::AudioProcessorEditor> base;
        DecaTrackEditor* editor = nullptr;
        juce::Component* view = nullptr;
        juce::File folder;

        explicit Bench (const juce::File& out) : folder (out)
        {
            processor.prepareToPlay (48000.0, 512);
            base.reset (processor.createEditor());
            editor = dynamic_cast<DecaTrackEditor*> (base.get());
            editor->setSize ((int) decatrack::ui::kBaseWidth, (int) decatrack::ui::kBaseHeight);
            pump (2500); // kit de démo chargé

            for (auto* child : editor->getChildren())
                if (child->isVisible() && child->getWidth() == editor->getWidth()) // la vue
                    view = child;
        }

        // Ferme la fenêtre et la rouvre sur le même processeur.
        void reopen()
        {
            base.reset();
            base.reset (processor.createEditor());
            editor = dynamic_cast<DecaTrackEditor*> (base.get());
            editor->setSize ((int) decatrack::ui::kBaseWidth, (int) decatrack::ui::kBaseHeight);
            pump (600);
            view = nullptr;

            for (auto* child : editor->getChildren())
                if (child->isVisible() && child->getWidth() == editor->getWidth()) // la vue
                    view = child;
        }

        juce::MouseEvent event (juce::Component& component, juce::Point<float> pos, int flags)
        {
            const auto now = juce::Time::getCurrentTime();
            return { juce::Desktop::getInstance().getMainMouseSource(), pos, juce::ModifierKeys (flags), 0.5f, 0.0f, 0.0f,
                     0.0f, 0.0f, &component, &component, now, pos, now, 1, false };
        }

        // Clic à une position de référence (contenu) ; le grand écran a son propre composant.
        void click (juce::Point<float> position, int flags = kLeft)
        {
            const auto pos = position.translated (decatrack::ui::kContentLeft, 0.0f);
            auto* target = view->getComponentAt (pos.toInt());
            auto& component = target != nullptr ? *target : *view;
            const auto local = component.getLocalPoint (view, pos);
            component.mouseDown (event (component, local, flags));
            component.mouseUp (event (component, local, flags));
            pump (150);
        }

        void click (juce::Rectangle<float> zone, int flags = kLeft) { click (zone.getCentre(), flags); }

        void doubleClick (juce::Rectangle<float> zone)
        {
            click (zone);
            const auto pos = zone.getCentre().translated (decatrack::ui::kContentLeft, 0.0f);
            view->mouseDoubleClick (event (*view, pos, kLeft));
            pump (150);
        }

        // Une case du séquenceur : ligne 0 à 7 du lot montré.
        void cell (int row, int column, int flags = kLeft) { click (decatrack::ui::hw::seqCell (row, column), flags); }

        void key (int code) { editor->keyPressed (juce::KeyPress (code)); pump (150); }
        void track (int t) { key (juce::KeyPress::F1Key + t); }

        void edit (const std::function<void (model::Project&)>& fn)
        {
            processor.editProject ("Manuel", [&] (model::Project& p) { fn (p); });
            pump (400);
        }

        juce::Image snapshot (float scale)
        {
            return editor->createComponentSnapshot (editor->getLocalBounds(), true, scale);
        }

        void save (const juce::Image& image, const char* name)
        {
            const auto file = folder.getChildFile (juce::String (name) + ".png");
            file.deleteFile();
            juce::FileOutputStream out (file);
            juce::PNGImageFormat png;
            const bool ok = out.openedOk() && png.writeImageToStream (image, out);
            std::printf ("%s %s\n", ok ? "ok    " : "ECHEC ", name);
        }

        void shot (const char* name, int wait = 2300)
        {
            pump (wait); // le message de la dernière action s'efface
            save (snapshot (1.25f), name);
        }

        void overview()
        {
            constexpr float scale = 1.25f;
            pump (2300);
            auto image = snapshot (scale);
            drawMarks (image, scale);
            save (image, "01-fenetre");
        }

        // Pastilles numérotées. Le Graphics est détruit avant l'écriture du PNG (images Direct2D).
        static void drawMarks (juce::Image& image, float scale)
        {
            juce::Graphics g (image);
            g.addTransform (juce::AffineTransform::translation (decatrack::ui::kContentLeft, 0.0f).scaled (scale));

            const juce::Point<float> marks[] = {
                { 676.0f, 12.0f },   // 1 annuler, refaire
                { 374.0f, 10.0f },   // 2 pattern, projet
                { 1184.0f, 12.0f },  // 3 MASTER
                { 850.0f, 12.0f },   // 4 MIDI, MIX, SKIN, SAVE, RELOAD, LEVEL
                { 30.0f, 108.0f },   // 5 pages de piste
                { 144.0f, 108.0f },  // 6 écran
                { 1108.0f, 106.0f }, // 7 bank, pattern, part, chaîne, preset, recorders
                { 170.0f, 448.0f },  // 8 encodeurs
                { 340.0f, 528.0f },  // 9 scènes, crossfader, Freeze, Fill
                { 24.0f, 490.0f },   // 10 tempo
                { 24.0f, 624.0f },   // 11 transport
                { 24.0f, 726.0f },   // 12 mode des pads
                { 24.0f, 820.0f },   // 13 page des pas
                { 340.0f, 610.0f },  // 14 lots et lignes de pistes
                { 600.0f, 610.0f },  // 15 pas
            };

            int number = 1;

            for (const auto& centre : marks)
            {
                const auto circle = juce::Rectangle<float> (22.0f, 22.0f).withCentre (centre);
                g.setColour (juce::Colour (0xffff3b7f));
                g.fillEllipse (circle);
                g.setColour (juce::Colours::white);
                g.drawEllipse (circle, 1.5f);
                g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
                g.drawText (juce::String (number++), circle, juce::Justification::centred);
            }
        }
    };
}
