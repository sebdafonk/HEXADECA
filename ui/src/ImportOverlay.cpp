#include "ImportOverlay.h"
#include "PanelLayout.h"
#include "PanelRenderer.h"

#include <algorithm>

namespace decatrack::ui
{
    namespace
    {
        constexpr int kTimerHz = 30;
        constexpr float kConversionShare = 0.5f; // part de la barre ; le reste : chargement des samples
        constexpr int kStages = 6;

        juce::String stageText (const external::ImportProgress& p)
        {
            using external::ImportStage;
            const auto count = [&p] { return " " + juce::String (p.done) + " / " + juce::String (p.total); };
            juce::String text;

            switch (p.stage)
            {
                case ImportStage::Project: text = "Reading project"; break;
                case ImportStage::Locate:  text = "Locating samples";
                                           if (p.done > 0) text << " (" << p.done << " files searched)";
                                           break;
                case ImportStage::Samples: text = "Reading samples" + count(); break;
                case ImportStage::Banks:   text = "Reading banks" + count(); break;
                case ImportStage::Convert: text = "Converting banks" + count(); break;
            }

            return juce::String ((int) p.stage + 1) + "/" + juce::String (kStages) + "  " + text;
        }
    }

    ImportOverlay::ImportOverlay (juce::String setName, std::filesystem::path setFolder,
                                  external::ImportOptions importOptions, Callbacks cb)
        : juce::Thread ("HEXADECA import"), name (std::move (setName)), folder (std::move (setFolder)),
          options (std::move (importOptions)), callbacks (std::move (cb))
    {
        options.progress = [this] (const external::ImportProgress& p)
        {
            const std::scoped_lock lock (progressMutex);
            progress = p;
            return ! threadShouldExit();
        };

        stage = stageText ({});
        setWantsKeyboardFocus (false);
        startThread();
        startTimerHz (kTimerHz);
    }

    ImportOverlay::~ImportOverlay()
    {
        stopTimer();
        stopThread (-1); // jamais tué : l'import s'arrête à son prochain point de suivi
    }

    void ImportOverlay::run()
    {
        result = external::importProject (folder, options);
        conversionDone.store (true, std::memory_order_release);
    }

    void ImportOverlay::timerCallback()
    {
        if (loading)
        {
            showLoading();
            return;
        }

        if (! conversionDone.load (std::memory_order_acquire))
        {
            external::ImportProgress p;

            {
                const std::scoped_lock lock (progressMutex);
                p = progress;
            }

            stage = stageText (p);
            fraction = p.fraction * kConversionShare;
            repaint();
            return;
        }

        loading = true;
        slots = callbacks.converted (std::move (result));
        showLoading();
    }

    void ImportOverlay::showLoading()
    {
        const auto done = (int) std::count_if (slots.begin(), slots.end(), [this] (Slot s)
        {
            return callbacks.state (s) != sample::SlotState::Loading;
        });
        const int total = (int) slots.size();

        if (done == total)
        {
            stopTimer();
            const auto finished = std::move (callbacks.finished); // « this » peut disparaître ici
            finished();
            return;
        }

        stage = juce::String (kStages) + "/" + juce::String (kStages) + "  Loading samples " + juce::String (done)
                + " / " + juce::String (total);
        fraction = kConversionShare + (1.0f - kConversionShare) * (float) done / (float) total;
        repaint();
    }

    void ImportOverlay::paint (juce::Graphics& g)
    {
        g.fillAll (juce::Colours::black.withAlpha (0.65f));

        const float scale = (float) getWidth() / kBaseWidth;
        const auto panel = juce::Rectangle<float> (560.0f * scale, 150.0f * scale).withCentre (getLocalBounds().toFloat().getCentre());
        g.setColour (juce::Colour (0xff15171a));
        g.fillRoundedRectangle (panel, 8.0f * scale);
        g.setColour (colours::lcdBorder);
        g.drawRoundedRectangle (panel, 8.0f * scale, 1.5f * scale);

        auto area = panel.reduced (24.0f * scale, 20.0f * scale);
        g.setColour (colours::label);
        g.setFont (juce::Font (juce::FontOptions (19.0f * scale, juce::Font::bold)));
        g.drawText ("IMPORTING " + name, area.removeFromTop (28.0f * scale), juce::Justification::centredLeft);

        area.removeFromTop (12.0f * scale);
        g.setFont (juce::Font (juce::FontOptions (15.0f * scale)));
        auto line = area.removeFromTop (24.0f * scale);
        g.setColour (colours::accent);
        g.drawText (juce::String ((int) (fraction * 100.0f)) + " %", line.removeFromRight (60.0f * scale),
                    juce::Justification::centredRight);
        g.setColour (colours::silk);
        g.drawText (stage, line, juce::Justification::centredLeft);

        area.removeFromTop (10.0f * scale);
        auto bar = area.removeFromTop (12.0f * scale);
        g.setColour (juce::Colour (0xff040405));
        g.fillRoundedRectangle (bar, 3.0f * scale);
        g.setColour (colours::accent);
        g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * juce::jlimit (0.0f, 1.0f, fraction)), 3.0f * scale);
    }
}
