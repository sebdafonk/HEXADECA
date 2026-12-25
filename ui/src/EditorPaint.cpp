#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <decatrack/core/fx/FxKnobs.h>
#include <decatrack/core/session/ControlMapping.h>
#include <decatrack/core/session/SliceEditing.h>
#include <decatrack/core/session/FxMapping.h>
#include <decatrack/core/session/LockEditing.h>
#include <decatrack/core/session/PatternEditing.h>
#include <decatrack/core/session/TrigEditing.h>

namespace decatrack
{
    namespace
    {
        juce::String fromUtf8 (const std::string& text) { return juce::String::fromUTF8 (text.data(), (int) text.size()); }
    }

    ui::ScreenInfo DecaTrackEditor::makeScreenInfo() const
    {
        ui::ScreenInfo info;
        const auto& s = sound (selectedTrack);
        const int shown = shownPage(); // SRC et SETUP dépendent de la machine
        const auto& setup = project.sampleSetup (s.machine, currentSlot()); // verrou de sample compris

        const auto value = [this] (model::ParamId id) { return paramValue (id); };
        fillPageParams (info, shown);


        const bool streamed = s.machine == model::MachineType::Static;
        const int slot = s.machine == model::MachineType::Flex || streamed ? currentSlot() : -1;

        if (model::isValidFlexSlot (slot))
        {
            info.slotText = (streamed ? "STAT " : "FLEX ") + juce::String (slot + 1).paddedLeft ('0', 3);
            const auto& file = streamed ? project.staticSample (slot) : project.flexSample (slot);
            info.fileName = juce::File (fromUtf8 (file)).getFileName();
        }
        else
        {
            info.slotText = juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x94 empty \xe2\x80\x94"));
        }

        switch (slotStatus.state)
        {
            case sample::SlotState::Ready:
                info.overview = slotStatus.overview;
                break;
            case sample::SlotState::Loading:
                info.sampleState = "Loading...";
                break;
            case sample::SlotState::Failed:
                info.sampleState = "Error: " + fromUtf8 (slotStatus.error);
                break;
            case sample::SlotState::Empty:
                info.sampleState = juce::String (juce::CharPointer_UTF8 (
                    "LOAD, or drop a WAV / AIFF"));
                break;
        }

        info.start = value (model::ParamId::Start);
        info.length = value (model::ParamId::Length);
        info.slice = model::sliceIndex (setup, value (model::ParamId::Slice));

        if (setup.hasSlices())
            for (const auto& slice : session::withFreeSlices (setup).points)
                info.sliceZones.emplace_back (slice.start, slice.end);

        info.trimStart = setup.trimStart;
        info.trimEnd = setup.trimEnd;
        info.trimLoop = setup.loopPoint;
        info.playheads = playheads;

        if (info.slice < 0 && setup.hasTrim()) // sans slice : start et length à l'intérieur du trim
        {
            const float width = setup.trimEnd - setup.trimStart;
            info.start = setup.trimStart + info.start * width;
            info.length = juce::jmin (info.length * width, setup.trimEnd - info.start);
        }

        if (info.slice >= 0) // zone jouée : start et length à l'intérieur de la slice (ou des SLEN slices)
        {
            auto zone = info.sliceZones[(size_t) info.slice];
            info.sliceLast = juce::jmin (info.slice + juce::roundToInt (value (model::ParamId::SliceCount)),
                                         (int) info.sliceZones.size()) - 1;

            for (int i = info.slice + 1; i <= info.sliceLast; ++i)
                zone.second = juce::jmax (zone.second, info.sliceZones[(size_t) i].second);

            const float width = zone.second - zone.first;
            info.start = zone.first + info.start * width;
            info.length = juce::jmin (info.length * width, zone.second - info.start);
        }
        fillLfoScreen (info, page);
        info.prompt = delayControl() ? freezePrompt() : modePrompt();
        fillMachineScreen (info); // Thru, Neighbor, Pickup (EditorMachines.cpp)
        fillMidiScreen (info);    // machine MIDI : accord, arpégiateur (EditorMidiMachine.cpp)
        fillRecorderScreen (info); // page REC, slots Ri (EditorRecorders.cpp)
        fillSlotScreen (info);    // liste des slots en mode SLOTS
        fillSliceScreen (info);   // éditeur de slices : remplace les réglages de la page
        return info;
    }

    void DecaTrackEditor::fillPageParams (ui::ScreenInfo& info, int shown) const
    {
        const auto& s = sound (selectedTrack);
        const auto& setup = project.sampleSetup (s.machine, currentSlot()); // verrou de sample compris
        const auto value = [this, shown] (model::ParamId id) { return paramValue (id, shown); };

        // Slot d'effet (pages FX1, FX2) : réglages en vigueur au pas sélectionné, de la scène ou de la part.
        const auto fxSlotAt = [&] (int slot)
        {
            fx::FxSlotSettings settings;
            settings.type = fx::fxTypeFromValue (value (model::fxTypeParam (slot)));

            for (int knob = 0; knob < fx::kFxKnobs; ++knob)
                settings.knobs[(size_t) knob] = value (model::fxKnobParam (slot, knob));

            return settings;
        };

        for (int k = 0; k < ui::kNumParams; ++k)
        {
            info.paramNames[(size_t) k] = session::pageParamName (shown, k);
            info.paramLongNames[(size_t) k] = session::pageParamLongName (shown, k);
            const auto fxId = session::pageParam (shown, k);

            if (fxId && model::fxKnobOf (*fxId) >= 0) // module 2.6 : sens selon le type du slot
            {
                const auto slot = fxSlotAt (model::fxSlotOf (*fxId));
                const int knob = model::fxKnobOf (*fxId);
                info.paramNames[(size_t) k] = session::fxKnobName (slot.type, knob);
                info.paramLongNames[(size_t) k] = {}; // les réglages d'effet ont déjà leur nom
                info.active[(size_t) k] = session::fxKnobUsed (slot.type, knob);
                info.knobs[(size_t) k] = (float) slot.knobs[(size_t) knob];
                info.paramValues[(size_t) k] = session::formatFxKnob (slot, knob);
                info.locked[(size_t) k] = paramLocked (*fxId, shown);
            }
            else if (const auto id = session::pageParam (shown, k))
            {
                info.active[(size_t) k] = true;
                info.knobs[(size_t) k] = session::paramToKnob (*id, value (*id));
                info.paramValues[(size_t) k] = session::formatParamFor (s.machine, *id, value (*id));
                info.locked[(size_t) k] = paramLocked (*id, shown);
            }
            else if (const auto which = session::pageSetupKnob (shown, k); which == session::SetupKnob::Machine)
            {
                info.active[(size_t) k] = true;
                info.knobs[(size_t) k] = session::machineToKnob (s.machine);
                info.paramValues[(size_t) k] = session::machineName (s.machine);
            }
            else if (which != session::SetupKnob::None)
            {
                info.active[(size_t) k] = true;
                info.knobs[(size_t) k] = session::setupToKnob (which, setup);
                info.paramValues[(size_t) k] = session::formatSetup (which, setup);
            }
        }
    }
}
