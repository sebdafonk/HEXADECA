#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <decatrack/core/sample/SampleOverview.h>

#include <cmath>

// Zoom de la forme d'onde de l'éditeur de slices : molette sur l'écran (Maj + molette : défiler),
// encodeur F (ZOOM, x1..x64) ; clic droit maintenu et glissé vers le haut (avant) ou le bas (arrière).
// La vue montre [sliceView, sliceView + 1 / sliceZoom) du sample et suit le repère ; zoomée, la
// forme d'onde est recalculée depuis le fichier décodé.
namespace decatrack
{
    namespace
    {
        constexpr float kMaxSliceZoom = 64.0f;
        constexpr int kZoomColumns = 512;
    }

    float DecaTrackEditor::sliceViewToSample (float screenFraction) const
    {
        return juce::jlimit (0.0f, 1.0f, sliceView + juce::jlimit (0.0f, 1.0f, screenFraction) / sliceZoom);
    }

    void DecaTrackEditor::setSliceZoom (float zoom, float anchor)
    {
        const float oldLength = 1.0f / sliceZoom;
        const float relative = oldLength > 0.0f ? (anchor - sliceView) / oldLength : 0.5f;
        sliceZoom = juce::jlimit (1.0f, kMaxSliceZoom, zoom);
        const float length = 1.0f / sliceZoom;
        sliceView = juce::jlimit (0.0f, 1.0f - length, anchor - juce::jlimit (0.0f, 1.0f, relative) * length);
        repaint();
    }

    void DecaTrackEditor::followSliceMarker()
    {
        const float length = 1.0f / sliceZoom;

        if (sliceMarker < sliceView || sliceMarker > sliceView + length) // hors de la vue : recentrée
            sliceView = juce::jlimit (0.0f, 1.0f - length, sliceMarker - 0.5f * length);
    }

    void DecaTrackEditor::fillSliceZoom (ui::ScreenInfo& info) const
    {
        info.viewStart = sliceView;
        info.viewLength = 1.0f / sliceZoom;

        if (sliceZoom <= 1.0f && viewChannel < 0)
            return;

        model::MachineType machine;
        int slot = -1;

        if (! sliceTarget (machine, slot))
            return;

        const auto& file = machine == model::MachineType::Static ? project.staticSample (slot) : project.flexSample (slot);
        const auto key = juce::String::fromUTF8 (file.c_str()) + "|" + juce::String (sliceView, 6) + "|" + juce::String (sliceZoom, 4) + "|" + juce::String (viewChannel);

        if (key != zoomKey)
        {
            double rate = 0.0;
            const auto* audio = decodedSampleFile (file, rate);
            zoomOverview.clear();

            if (audio != nullptr)
            {
                const auto frames = (double) audio->numFrames();
                zoomOverview = sample::computeOverviewRange (*audio, (std::int64_t) (sliceView * frames),
                                                             (std::int64_t) std::ceil ((sliceView + info.viewLength) * frames),
                                                             kZoomColumns, viewChannel);
            }

            zoomKey = key;
        }

        if (! zoomOverview.empty())
            info.overview = zoomOverview;
    }
}
