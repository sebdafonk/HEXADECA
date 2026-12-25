#include "PluginEditor.h"

#include <decatrack/core/fx/FxKnobs.h>
#include <decatrack/core/session/ControlMapping.h>
#include <decatrack/core/session/FxMapping.h>

// Texte d'un encodeur à une position donnée, pour la saisie au clavier (hardware/HardwareEntry.cpp).
namespace decatrack
{
    juce::String DecaTrackEditor::knobText (int knob, float position) const
    {
        const int k = knob - ui::kKnobFirstParam;
        const int shown = shownPage();

        if (const auto id = knobParam (knob))
        {
            const float value = session::knobToParam (*id, position);

            if (model::fxKnobOf (*id) < 0)
                return session::formatParam (*id, value);

            // Réglage d'effet : son texte dépend du type du slot.
            const int slot = model::fxSlotOf (*id);
            fx::FxSlotSettings settings;
            settings.type = fx::fxTypeFromValue (paramValue (model::fxTypeParam (slot)));

            for (int other = 0; other < fx::kFxKnobs; ++other)
                settings.knobs[(size_t) other] = paramValue (model::fxKnobParam (slot, other));

            settings.knobs[(size_t) model::fxKnobOf (*id)] = value;
            return session::formatFxKnob (settings, model::fxKnobOf (*id));
        }

        const auto which = session::pageSetupKnob (shown, k);

        if (which == session::SetupKnob::None || which == session::SetupKnob::Machine)
            return {};

        const auto& setup = project.sampleSetup (sound (selectedTrack).machine, currentSlot());
        return session::formatSetup (which, session::knobToSetup (which, position, setup));
    }
}
