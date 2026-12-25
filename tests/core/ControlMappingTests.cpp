#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <decatrack/core/model/MixSettings.h>
#include <decatrack/core/session/ControlMapping.h>

#include <cstring>

using namespace decatrack;
using namespace decatrack::session;
using model::ParamId;

TEST_CASE ("Knob pages map to part parameters", "[core][session][knobs]")
{
    CHECK (pageParam (kSrcPage, 0) == ParamId::Pitch);
    CHECK (pageParam (kSrcPage, 4) == ParamId::Gate);
    CHECK (pageParam (kSrcPage, kParamsPerPage - 1) == ParamId::Slice); // module 2.3
    CHECK (pageParam (kAmpPage, 4) == ParamId::Volume);
    CHECK (pageParam (kAmpPage, 5) == ParamId::Pan);
    CHECK (pageParam (kAmpPage + 1, 0) == model::ParamId::Lfo1Speed); // LFO : module 2.5
    CHECK (pageParam (kAmpPage + 2, 0) == model::ParamId::Fx1A);        // FX1 : module 2.6
    CHECK_FALSE (pageParam (kLfoDesignPage, 0).has_value());
    CHECK_FALSE (pageParam (-1, 0).has_value());
    CHECK_FALSE (pageParam (kSrcPage, kParamsPerPage).has_value());

    CHECK (std::strcmp (pageParamName (kSrcPage, 0), "PTCH") == 0);
    CHECK (std::strcmp (pageParamName (kNumParamPages - 1, 0), "F2A") == 0);
    CHECK (std::strcmp (pageParamName (kFx1TypePage, 1), "-") == 0);

    // Chaque paramètre n'apparaît qu'une fois.
    int seen[model::kNumTrackParams] {};
    for (int page = 0; page < kNumAllPages; ++page)
        for (int knob = 0; knob < kParamsPerPage; ++knob)
            if (const auto id = pageParam (page, knob))
                ++seen[model::paramIndex (*id)];

    for (int i = 0; i < model::kNumTrackParams; ++i) // PTCH : pages SRC et Pickup
        CHECK (seen[i] <= (i == model::paramIndex (model::ParamId::Pitch) ? 2 : 1));
}

TEST_CASE ("MIDI machine pages replace SRC, AMP, FX1 and FX2", "[core][session][knobs][machines]")
{
    using model::MachineType;
    using model::ParamId;

    CHECK (machinePage (kSrcPage, MachineType::Midi) == kMidiNotePage);
    CHECK (machinePage (kSrcSetupPage, MachineType::Midi) == kMidiSetupPage);
    CHECK (machinePage (kAmpPage, MachineType::Midi) == kMidiArpPage);
    CHECK (machinePage (kTrigPage, MachineType::Midi) == kMidiArpSetupPage);
    CHECK (machinePage (kFx1Page, MachineType::Midi) == kMidiCtrl1Page);
    CHECK (machinePage (kFx1Page + 1, MachineType::Midi) == kMidiCtrl1Page + 1);
    CHECK (machinePage (kLfoPage, MachineType::Midi) == kLfoPage); // LFO : les memes pages, destinations MIDI
    CHECK (machinePage (kSrcPage, MachineType::Flex) == kSrcPage);

    CHECK (pageParam (kMidiNotePage, 0) == ParamId::MidiNote);
    CHECK (pageParam (kMidiArpPage, 2) == ParamId::ArpMode);
    CHECK (pageParam (kMidiCtrl1Page, 0) == ParamId::MidiPitchBend);
    CHECK (pageParam (kMidiCtrl1Page, 2) == ParamId::MidiCc1);
    CHECK (pageParam (kMidiCtrl1Page + 1, 5) == model::midiCtrlParam (11));
    CHECK (pageSetupKnob (kMidiSetupPage, 4) == SetupKnob::Machine);
    CHECK (std::strcmp (pageParamName (kMidiCtrl1Page, 2), "CC1") == 0);
    CHECK (std::strcmp (pageTitle (kMidiCtrl1Page), "CTRL1") == 0);

    for (const int page : { kMidiSetupPage, kMidiArpSetupPage, kMidiCtrl1SetupPage, kMidiCtrl1SetupPage + 1 })
        CHECK_FALSE (pageLockable (page));

    for (const int page : { kMidiNotePage, kMidiArpPage, kMidiCtrl1Page, kMidiCtrl1Page + 1 })
        CHECK (pageLockable (page));

    CHECK (isMidiPage (kMidiArpPage));
    CHECK_FALSE (isMidiPage (kTrigPage));
    CHECK (formatParam (ParamId::MidiNote, 60.0f) == "C3");
    CHECK (formatParam (ParamId::MidiCc1, -1.0f) == "OFF");
    CHECK (formatParam (ParamId::ArpMode, 2.0f) == "UP");
    CHECK (formatParam (ParamId::MidiChannel, 0.0f) == "TRK");
    CHECK (formatParamFor (MachineType::Midi, model::lfoParam (0, model::LfoField::Dest), 4.0f) == "CC2");
    CHECK (formatParamFor (MachineType::Flex, model::lfoParam (0, model::LfoField::Dest), 4.0f) == "FREQ");
}

TEST_CASE ("Setup pages never lock", "[core][session][knobs]")
{
    for (const int page : { kSrcSetupPage, kLiveSetupPage, kLfo1Page, kLfo1Page + 2, kLfoDesignPage, kFx1TypePage, kFx1TypePage + 1 })
        CHECK_FALSE (pageLockable (page));

    for (const int page : { kSrcPage, kAmpPage, kAmpFilterPage, kAmpEqPage, kFx1Page, kFx1Page + 1 })
        CHECK (pageLockable (page));
}

TEST_CASE ("Knob positions round trip to parameter values", "[core][session][knobs]")
{
    for (int i = 0; i < model::kNumTrackParams; ++i)
    {
        const auto id = static_cast<ParamId> (i);
        const auto& info = model::paramInfo (id);

        if (model::isFxParam (id) && model::fxKnobOf (id) < 0) // type d'effet : ordre de la liste (Fx1ChoiceTests)
            continue;

        CHECK (knobToParam (id, 0.0f) == Catch::Approx (info.minValue));
        CHECK (knobToParam (id, 1.0f) == Catch::Approx (info.maxValue));
        CHECK (paramToKnob (id, info.minValue) == Catch::Approx (0.0f).margin (1e-6));
        CHECK (paramToKnob (id, info.maxValue) == Catch::Approx (1.0f));
        CHECK (paramToKnob (id, info.defaultValue) >= 0.0f);

        const float value = knobToParam (id, paramToKnob (id, info.defaultValue));
        CHECK (value == Catch::Approx (info.defaultValue).margin (1e-3));
    }

    CHECK (knobToParam (ParamId::Pitch, 0.51f) == 0.0f);          // demi-ton entier
    CHECK (knobToParam (ParamId::Loop, 0.2f) == 0.0f);            // OFF, ON, AUTO : valeurs entières
    CHECK (knobToParam (ParamId::Loop, 0.5f) == 1.0f);
    CHECK (knobToParam (ParamId::Loop, 1.0f) == 2.0f);
    CHECK (knobToParam (ParamId::Stretch, 1.0f) == 3.0f);
    CHECK (knobToParam (ParamId::Attack, 0.5f) == Catch::Approx (1250.0f)); // courbe au cube
    CHECK (knobToParam (ParamId::Gate, 1.0f / 9.0f) == Catch::Approx (0.25f)); // une octave par 1/9
    CHECK (knobToParam (ParamId::Volume, -3.0f) == 0.0f);         // bornes
    CHECK (paramToKnob (ParamId::Volume, 99.0f) == 1.0f);
}

TEST_CASE ("Parameter values are formatted for the screen", "[core][session][knobs]")
{
    CHECK (formatParam (ParamId::Pitch, 7.0f) == "+7");
    CHECK (formatParam (ParamId::Pitch, -12.0f) == "-12");
    CHECK (formatParam (ParamId::Pitch, -0.0f) == "0");
    CHECK (formatParam (ParamId::Pan, 0.0f) == "C");
    CHECK (formatParam (ParamId::Pan, -0.5f) == "L50");
    CHECK (formatParam (ParamId::Release, 120.0f) == "120ms");
    CHECK (formatParam (ParamId::Release, 1500.0f) == "1.50s");
    CHECK (formatParam (ParamId::Loop, 1.0f) == "ON");
    CHECK (formatParam (ParamId::Gate, 2.0f) == "2 stp");
    CHECK (formatParam (ParamId::Volume, 0.8f) == "0.80");
}

TEST_CASE ("Level knob covers silence to the maximum gain", "[core][session][knobs]")
{
    CHECK (knobToLevelDb (0.0f) == model::kMixLevelMinDb);
    CHECK (knobToLevelDb (1.0f) == model::kMixLevelMaxDb);
    CHECK (levelDbToKnob (model::kMixLevelMinDb) == 0.0f);
    CHECK (levelDbToKnob (-1000.0f) == 0.0f);
    CHECK (levelDbToKnob (model::kMixLevelMaxDb) == 1.0f);

    const float unity = levelDbToKnob (0.0f);
    CHECK (unity > 0.65f);
    CHECK (unity < 0.8f);
    CHECK (knobToLevelDb (unity) == Catch::Approx (0.0f).margin (1e-4));

    for (float db = model::kMixLevelMinDb; db <= model::kMixLevelMaxDb; db += 4.0f)
        CHECK (knobToLevelDb (levelDbToKnob (db)) == Catch::Approx (db).margin (1e-3));

    CHECK (formatLevelDb (model::kMixLevelMinDb) == "-inf dB");
    CHECK (formatLevelDb (-6.0f) == "-6.0 dB");
    CHECK (formatLevelDb (0.0f) == "+0.0 dB");
}

TEST_CASE ("Machine pages and the machine knob", "[core][session][knobs][machines]")
{
    using model::MachineType;

    CHECK (machinePage (kSrcPage, MachineType::Flex) == kSrcPage);
    CHECK (machinePage (kSrcSetupPage, MachineType::Static) == kSrcSetupPage);
    CHECK (machinePage (kSrcPage, MachineType::Thru) == kSrcThruPage);
    CHECK (machinePage (kSrcPage, MachineType::Neighbor) == kSrcNeighborPage);
    CHECK (machinePage (kSrcPage, MachineType::Pickup) == kSrcPickupPage);
    CHECK (machinePage (kSrcSetupPage, MachineType::Pickup) == kLiveSetupPage);
    CHECK (machinePage (kAmpPage, MachineType::Thru) == kAmpPage);

    for (const int page : { kSrcThruPage, kSrcNeighborPage, kSrcPickupPage, kLiveSetupPage })
        CHECK (pageKey (page) == kSrcPage);

    CHECK (pageParam (kSrcThruPage, 0) == model::ParamId::InSource);
    CHECK (pageParam (kSrcPickupPage, 2) == model::ParamId::LoopFeedback);
    CHECK (pageSetupKnob (kSrcSetupPage, 4) == SetupKnob::Machine);
    CHECK (pageSetupKnob (kLiveSetupPage, 4) == SetupKnob::Machine);
    CHECK (pageSetupKnob (kLiveSetupPage, 2) == SetupKnob::None);
    CHECK (std::strcmp (pageParamName (kSrcPickupPage, 3), "OP") == 0);

    for (const auto machine : { MachineType::Flex, MachineType::Thru, MachineType::Neighbor, MachineType::Pickup, MachineType::Midi })
        CHECK (knobToMachine (machineToKnob (machine)) == machine);

    CHECK (knobToMachine (2.0f) == MachineType::Midi);
    CHECK (formatParam (model::ParamId::LoopQuant, 4.0f) == "PTN");
    CHECK (formatParam (model::ParamId::InSource, 0.0f) == "A+B");
    CHECK (formatParam (model::ParamId::LoopMonitor, 2.0f) == "OFF");
    CHECK (formatParam (model::ParamId::LoopFeedback, 0.5f) == "50%");
}

