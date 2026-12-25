#include "PanelRenderer.h"

// Courbes partagées : forme d'un LFO ou marches dessinées (DESIGN), et repères des slices.
namespace decatrack::ui
{
    void drawLfoShape (juce::Graphics& g, juce::Rectangle<float> area, const ScreenInfo& info)
    {
        const auto ink = colours::lcdInk;
        const auto& shape = info.lfoShape;
        const int count = (int) shape.size();
        const auto yOf = [&] (float v) { return area.getCentreY() - juce::jlimit (-1.0f, 1.0f, v) * area.getHeight() * 0.5f; };

        g.setColour (ink.withAlpha (0.25f));
        g.drawRect (area, 1.0f);
        g.drawHorizontalLine ((int) area.getCentreY(), area.getX(), area.getRight());

        if (info.designEdit)
        {
            const float w = area.getWidth() / (float) count;

            for (int i = 0; i < count; ++i)
            {
                const float x = area.getX() + w * (float) i;
                const float y = yOf (shape[(size_t) i]);
                const auto bar = juce::Rectangle<float>::leftTopRightBottom (x + 1.5f, juce::jmin (y, area.getCentreY()),
                                                                              x + w - 1.5f, juce::jmax (y, area.getCentreY()));
                g.setColour (ink.withAlpha (0.55f));
                g.fillRect (bar);
                g.setColour (colours::accent);
                g.fillRect (juce::Rectangle<float> (x + 1.5f, y - 1.0f, w - 3.0f, 2.0f));
            }

            g.setColour (ink.withAlpha (0.6f));
            g.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 10.0f, juce::Font::plain)));
            g.drawText ("DRAW WITH THE MOUSE", area.reduced (3.0f, 1.0f), juce::Justification::topLeft);
            return;
        }

        // Deux cycles : un trait par point, séparation entre les cycles.
        g.drawVerticalLine ((int) area.getCentreX(), area.getY(), area.getBottom());
        juce::Path path;

        for (int i = 0; i < count; ++i)
        {
            const float x = area.getX() + area.getWidth() * (float) i / (float) juce::jmax (1, count - 1);
            const float y = yOf (shape[(size_t) i]);

            if (i == 0)
                path.startNewSubPath (x, y);
            else
                path.lineTo (x, y);
        }

        g.setColour (colours::accent);
        g.strokePath (path, juce::PathStrokeType (1.5f));
    }

    // Têtes de lecture : un trait à la position jouée, une pointe en haut vers le sens de lecture.
    void drawPlayheads (juce::Graphics& g, juce::Rectangle<float> area, const ScreenInfo& info)
    {
        for (const auto& [position, backwards] : info.playheads)
        {
            const float view = (position - info.viewStart) / info.viewLength;

            if (view < 0.0f || view > 1.0f)
                continue;

            const float x = area.getX() + (area.getWidth() - 1.0f) * view;
            g.setColour (juce::Colours::white);
            g.fillRect (x - 0.75f, area.getY(), 1.5f, area.getHeight());

            juce::Path tip;
            const float way = backwards ? -1.0f : 1.0f, y = area.getY() + 5.0f;
            tip.addTriangle (x, y - 5.0f, x, y + 5.0f, x + way * 8.0f, y);
            g.fillPath (tip);
        }
    }

    // Pickup : la boucle (ou ce qui s'enregistre, en rouge) avec sa tête de lecture ; le sens de lecture
    // est la pointe de la tête et des chevrons en bas.
    void drawLiveWave (juce::Graphics& g, juce::Rectangle<float> area, const ScreenInfo& info)
    {
        const auto ink = info.liveRecording ? juce::Colour (0xffe0364a) : juce::Colours::black.withAlpha (0.0f);
        g.setColour (info.liveRecording ? ink.withAlpha (0.18f) : juce::Colours::white.withAlpha (0.05f));
        g.fillRect (area);

        if (info.overview.empty())
            return;

        const float width = area.getWidth() / (float) info.overview.size();

        for (size_t i = 0; i < info.overview.size(); ++i)
        {
            const float h = juce::jmax (3.0f, info.overview[i] * area.getHeight());
            g.setColour (info.liveRecording ? ink : colours::lcdInk.withAlpha (0.9f));
            g.fillRect (area.getX() + (float) i * width, area.getCentreY() - h * 0.5f, juce::jmax (1.0f, width - 0.5f), h);
        }

        drawPlayheads (g, area, info);

        if (! info.liveRecording && ! info.playheads.empty())
        {
            const bool back = info.playheads.front().second;
            juce::Path way;
            const float y = area.getBottom() - 9.0f, dir = back ? -1.0f : 1.0f;

            for (int k = 0; k < 3; ++k)
            {
                const float x = area.getRight() - 30.0f + (float) k * 10.0f * dir + (back ? 20.0f : 0.0f);
                way.startNewSubPath (x - 3.0f * dir, y - 4.0f);
                way.lineTo (x, y);
                way.lineTo (x - 3.0f * dir, y + 4.0f);
            }

            g.setColour (colours::accent);
            g.strokePath (way, juce::PathStrokeType (1.5f));
        }
    }

    // Slices sur la forme d'onde : un trait à chaque début et fin, la slice choisie encadrée ; dans
    // l'éditeur, le repère (violet) et le point de boucle (rouge).
    void drawSliceMarks (juce::Graphics& g, juce::Rectangle<float> area, const ScreenInfo& info)
    {
        // Positions du sample -> écran, selon la vue (zoom de l'éditeur de slices).
        const auto view = [&] (float position) { return (position - info.viewStart) / info.viewLength; };
        const auto shown = [&] (float position) { return view (position) >= 0.0f && view (position) <= 1.0f; };
        const auto x = [&] (float position) { return (int) (area.getX() + (area.getWidth() - 1.0f) * view (position)); };

        // Hors du trim : assombri. Sélection de la page EDIT : éclaircie.
        const auto fillBetween = [&] (float from, float to, juce::Colour colour)
        {
            const float left = juce::jlimit (0.0f, 1.0f, view (from)), right = juce::jlimit (0.0f, 1.0f, view (to));

            if (right > left)
            {
                g.setColour (colour);
                g.fillRect (juce::Rectangle<float> (area.getX() + area.getWidth() * left, area.getY(), area.getWidth() * (right - left), area.getHeight()));
            }
        };

        if (info.trimStart > 0.0f || info.trimEnd < 1.0f)
        {
            fillBetween (0.0f, info.trimStart, juce::Colours::black.withAlpha (0.55f));
            fillBetween (info.trimEnd, 1.0f, juce::Colours::black.withAlpha (0.55f));
        }

        if (info.selFrom >= 0.0f && info.selTo > info.selFrom)
            fillBetween (info.selFrom, info.selTo, colours::accent.withAlpha (0.22f));

        g.setColour (colours::teal.withAlpha (0.45f));

        for (const auto& zone : info.sliceZones)
            for (const float edge : { zone.first, zone.second })
                if (edge > 0.0f && edge < 1.0f && shown (edge))
                    g.drawVerticalLine (x (edge), area.getY(), area.getBottom());

        if (info.slice >= 0 && info.slice < (int) info.sliceZones.size())
        {
            auto zone = info.sliceZones[(size_t) info.slice];

            for (int i = info.slice + 1; i <= info.sliceLast && i < (int) info.sliceZones.size(); ++i)
                zone.second = juce::jmax (zone.second, info.sliceZones[(size_t) i].second);

            const float left = juce::jlimit (0.0f, 1.0f, view (zone.first)), right = juce::jlimit (0.0f, 1.0f, view (zone.second));
            g.setColour (colours::teal);

            if (right > left)
                g.drawRect (juce::Rectangle<float> (area.getX() + area.getWidth() * left, area.getY(),
                                                    area.getWidth() * (right - left), area.getHeight()), 1.0f);
        }

        if (info.loopMark >= 0.0f && shown (info.loopMark))
        {
            g.setColour (colours::red);
            g.drawVerticalLine (x (info.loopMark), area.getY(), area.getBottom());
        }

        if (info.sliceEdit) // repères du trim : S (début), L (boucle), E (fin)
        {
            const auto flag = [&] (float position, const char* letter, juce::Colour colour)
            {
                if (position < 0.0f || ! shown (position))
                    return;

                g.setColour (colour);
                g.drawVerticalLine (x (position), area.getY(), area.getBottom());
                g.fillRect (juce::Rectangle<float> ((float) x (position), area.getBottom() - 11.0f, 9.0f, 11.0f));
                g.setColour (juce::Colours::black);
                g.setFont (juce::Font (juce::FontOptions (9.0f, juce::Font::bold)));
                g.drawText (letter, juce::Rectangle<float> ((float) x (position), area.getBottom() - 11.0f, 9.0f, 11.0f), juce::Justification::centred);
            };

            if (info.trimStart > 0.0f) flag (info.trimStart, "S", colours::lcdInk);
            if (info.trimEnd < 1.0f)   flag (info.trimEnd, "E", colours::lcdInk);
            if (info.trimLoop >= 0.0f) flag (info.trimLoop, "L", colours::red);
        }

        if (info.sliceEdit && info.marker >= 0.0f && shown (info.marker))
        {
            g.setColour (colours::accent);
            g.drawVerticalLine (x (info.marker), area.getY(), area.getBottom());
            g.fillRect (juce::Rectangle<float> ((float) x (info.marker) - 2.0f, area.getY(), 5.0f, 4.0f));
        }
    }
}
