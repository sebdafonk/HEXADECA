#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <decatrack/core/mod/Lfo.h>
#include <decatrack/core/session/ControlMapping.h>
#include <decatrack/core/session/SceneEditing.h>

// Pages LFO (module 2.5) : forme du LFO de la page LFO1..3 sur l'écran, forme dessinée (DESIGN).
namespace decatrack
{
    namespace
    {
        constexpr int kShapePoints = 240;  // deux cycles
        constexpr float kShapeCycles = 2.0f;
    }

    void DecaTrackEditor::fillLfoScreen (ui::ScreenInfo& info, int shown) const
    {
        if (shown == session::kLfoDesignPage)
        {
            info.designEdit = true;
            info.lfoShape.resize ((size_t) model::kLfoDesignSteps);

            for (int st = 0; st < model::kLfoDesignSteps; ++st)
                info.lfoShape[(size_t) st] = sound (selectedTrack).param (model::lfoDesignParam (st));

            return;
        }

        if (shown < session::kLfo1Page || shown >= session::kLfoDesignPage)
            return;

        // Forme du LFO, phase de départ comprise (réglages de la part : page sans lock).
        const int lfo = shown - session::kLfo1Page;
        const auto value = [&] (model::LfoField field) { return paramValue (model::lfoParam (lfo, field), shown); };

        const auto wave = static_cast<mod::LfoWave> (juce::jlimit (0, mod::kNumLfoWaves - 1, (int) (value (model::LfoField::Wave) + 0.5f)));
        const double phase = value (model::LfoField::Phase);
        mod::LfoDesign design {};

        for (int st = 0; st < model::kLfoDesignSteps; ++st)
            design[(size_t) st] = sound (selectedTrack).param (model::lfoDesignParam (st));

        info.lfoShape.resize ((size_t) kShapePoints);

        for (int i = 0; i < kShapePoints; ++i)
        {
            const double x = phase + (double) kShapeCycles * i / (kShapePoints - 1);
            const double cycle = std::floor (x);
            const auto key = (std::uint64_t) (std::int64_t) cycle * 0x9e3779b97f4a7c15ull + 1;
            info.lfoShape[(size_t) i] = (float) mod::lfoWaveValue (wave, x - cycle, key, design);
        }
    }

    void DecaTrackEditor::editDesignAt (juce::Point<float> basePos, juce::Rectangle<float> area)
    {
        if (area.getWidth() <= 0.0f || area.getHeight() <= 0.0f)
            return;

        const int step = juce::jlimit (0, model::kLfoDesignSteps - 1,
                                       (int) ((basePos.x - area.getX()) / area.getWidth() * (float) model::kLfoDesignSteps));
        const float raw = 1.0f - 2.0f * (basePos.y - area.getY()) / area.getHeight();
        const float newValue = std::round (juce::jlimit (-1.0f, 1.0f, raw) * 100.0f) / 100.0f;
        const auto id = model::lfoDesignParam (step);
        const int track = selectedTrack;

        if (sound (track).param (id) == newValue)
            return;

        // Toujours la forme de la part (ni p-lock ni lock de scène) ; un glisser = une étape d'undo.
        processor.editProject ("Design T" + std::to_string (track + 1), [&] (model::Project& p)
        {
            const auto ref = editRef();
            p.editPart (ref.bank, p.pattern (ref.bank, ref.pattern).partIndex).track (track).setParam (id, newValue);
        }, gestureId);

        refreshProject();
    }
}
