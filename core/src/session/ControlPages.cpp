#include <decatrack/core/session/ControlMapping.h>

namespace decatrack::session
{
    // Pages de paramètres : quel paramètre sous quel encodeur, noms courts, pages FUNC.
    namespace
    {
        using model::ParamId;

        struct PageSlot
        {
            bool used;
            ParamId id;
        };

        constexpr PageSlot kNone { false, ParamId::Pitch };

        constexpr PageSlot lfoSlot (int lfo, model::LfoField field) noexcept { return { true, model::lfoParam (lfo, field) }; }

        constexpr PageSlot lfoSetupRow (int lfo, int knob) noexcept
        {
            using model::LfoField;
            constexpr LfoField kFields[] = { LfoField::Dest, LfoField::Wave, LfoField::Mult, LfoField::Trig, LfoField::Phase };
            return knob < 5 ? lfoSlot (lfo, kFields[knob]) : kNone;
        }

#define DECATRACK_LFO_ROW(n) { lfoSetupRow (n, 0), lfoSetupRow (n, 1), lfoSetupRow (n, 2), lfoSetupRow (n, 3), lfoSetupRow (n, 4), lfoSetupRow (n, 5) }

        constexpr PageSlot fxSlot (int slot, int knob) noexcept { return { true, model::fxKnobParam (slot, knob) }; }

#define DECATRACK_FX_ROW(n) { fxSlot (n, 0), fxSlot (n, 1), fxSlot (n, 2), fxSlot (n, 3), fxSlot (n, 4), fxSlot (n, 5) }
#define DECATRACK_FX_TYPE_ROW(n) { { true, model::fxTypeParam (n) }, kNone, kNone, kNone, kNone, kNone }

        constexpr PageSlot kPages[29][kParamsPerPage] = {
            { { true, ParamId::Pitch }, { true, ParamId::Start }, { true, ParamId::Length },
              { true, ParamId::Rate }, { true, ParamId::Gate }, { true, ParamId::Slice } },
            { { true, ParamId::Attack }, { true, ParamId::Decay }, { true, ParamId::Sustain },
              { true, ParamId::Release }, { true, ParamId::Volume }, { true, ParamId::Pan } },
            { { true, ParamId::Stretch }, { true, ParamId::RateMode }, kNone, kNone, kNone, kNone }, // SETUP
            { { true, ParamId::FilterType }, { true, ParamId::FilterFreq }, { true, ParamId::FilterReso },
              { true, ParamId::FilterEnvDepth }, { true, ParamId::FilterAttack }, { true, ParamId::FilterDecay } }, // FILTER
            { { true, ParamId::EqLowFreq }, { true, ParamId::EqLowGain }, { true, ParamId::EqMidFreq },
              { true, ParamId::EqMidGain }, { true, ParamId::EqHighFreq }, { true, ParamId::EqHighGain } }, // EQ
            { lfoSlot (0, model::LfoField::Speed), lfoSlot (1, model::LfoField::Speed), lfoSlot (2, model::LfoField::Speed),
              lfoSlot (0, model::LfoField::Depth), lfoSlot (1, model::LfoField::Depth), lfoSlot (2, model::LfoField::Depth) }, // LFO
            DECATRACK_LFO_ROW (0), DECATRACK_LFO_ROW (1), DECATRACK_LFO_ROW (2), // LFO1..3
            { kNone, kNone, kNone, kNone, kNone, kNone }, // DESIGN
            DECATRACK_FX_ROW (0), DECATRACK_FX_ROW (1), // FX1, FX2
            DECATRACK_FX_TYPE_ROW (0), DECATRACK_FX_TYPE_ROW (1), // TYPE1, TYPE2
            { { true, ParamId::InSource }, { true, ParamId::InGain }, { true, ParamId::InSource2 },
              { true, ParamId::InGain2 }, kNone, kNone }, // THRU
            { kNone, kNone, kNone, kNone, kNone, kNone },                      // NBR
            { { true, ParamId::LoopDirection }, { true, ParamId::LoopLength }, { true, ParamId::LoopFeedback },
              { true, ParamId::LoopOp }, { true, ParamId::LoopMonitor }, { true, ParamId::Pitch } }, // LOOP
            { kNone, kNone, kNone, kNone, kNone, kNone },                      // SETUP sans sample
            { { true, ParamId::RecSource }, { true, ParamId::RecLength }, { true, ParamId::RecTrig },
              { true, ParamId::RecSource2 }, { true, ParamId::RecLoop }, { true, ParamId::RecQuant } }, // REC1
            { { true, ParamId::RecFadeIn }, { true, ParamId::RecFadeOut }, { true, ParamId::LoopMonitorLevel },
              { true, ParamId::LoopPlayQuant }, kNone, kNone },                 // REC2
            { { true, ParamId::RetrigCount }, { true, ParamId::RetrigTime }, { true, ParamId::TrigCount }, { true, ParamId::SliceCount }, kNone, kNone }, // TRIG
            { { true, ParamId::MidiNote }, { true, ParamId::MidiVel }, { true, ParamId::MidiLen },
              { true, ParamId::MidiNote2 }, { true, ParamId::MidiNote3 }, { true, ParamId::MidiNote4 } }, // NOTE
            { { true, ParamId::MidiChannel }, { true, ParamId::MidiBank }, { true, ParamId::MidiProgram },
              { true, ParamId::MidiSubBank }, kNone, kNone }, // NOTE SETUP
            { { true, ParamId::ArpTranspose }, { true, ParamId::ArpLegato }, { true, ParamId::ArpMode },
              { true, ParamId::ArpSpeed }, { true, ParamId::ArpRange }, { true, ParamId::ArpNoteLen } }, // ARP
            { { true, ParamId::ArpLength }, { true, ParamId::ArpScale }, { true, ParamId::ArpRoot }, kNone, kNone, kNone }, // ARP SETUP
            { { true, ParamId::MidiPitchBend }, { true, ParamId::MidiAftertouch }, { true, model::midiCtrlParam (2) },
              { true, model::midiCtrlParam (3) }, { true, model::midiCtrlParam (4) }, { true, model::midiCtrlParam (5) } }, // CTRL1
            { { true, model::midiCtrlParam (6) }, { true, model::midiCtrlParam (7) }, { true, model::midiCtrlParam (8) },
              { true, model::midiCtrlParam (9) }, { true, model::midiCtrlParam (10) }, { true, model::midiCtrlParam (11) } }, // CTRL2
            { kNone, kNone, { true, model::midiCcNumParam (0) }, { true, model::midiCcNumParam (1) },
              { true, model::midiCcNumParam (2) }, { true, model::midiCcNumParam (3) } }, // CTRL1 SETUP
            { { true, model::midiCcNumParam (4) }, { true, model::midiCcNumParam (5) }, { true, model::midiCcNumParam (6) },
              { true, model::midiCcNumParam (7) }, { true, model::midiCcNumParam (8) }, { true, model::midiCcNumParam (9) } }, // CTRL2 SETUP
        };
#undef DECATRACK_LFO_ROW
#undef DECATRACK_FX_ROW
#undef DECATRACK_FX_TYPE_ROW

        int tableRow (int page) noexcept
        {
            switch (page)
            {
                case kSrcPage:       return 0;
                case kAmpPage:       return 1;
                case kSrcSetupPage:  return 2;
                case kAmpFilterPage: return 3;
                case kAmpEqPage:     return 4;
                case kLfoPage:       return 5;
                case kLfo1Page:      return 6;
                case kLfo1Page + 1:  return 7;
                case kLfo1Page + 2:  return 8;
                case kLfoDesignPage: return 9;
                case kFx1Page:       return 10;
                case kFx1Page + 1:   return 11;
                case kFx1TypePage:   return 12;
                case kFx1TypePage + 1: return 13;
                case kSrcThruPage:     return 14;
                case kSrcNeighborPage: return 15;
                case kSrcPickupPage:   return 16;
                case kLiveSetupPage:   return 17;
                case kRecPage:         return 18;
                case kRec2Page:        return 19;
                case kTrigPage:        return 20;
                case kMidiNotePage:    return 21;
                case kMidiSetupPage:   return 22;
                case kMidiArpPage:     return 23;
                case kMidiArpSetupPage: return 24;
                case kMidiCtrl1Page:   return 25;
                case kMidiCtrl1Page + 1: return 26;
                case kMidiCtrl1SetupPage: return 27;
                case kMidiCtrl1SetupPage + 1: return 28;
                default:             return -1;
            }
        }

        constexpr const char* kShortNames[model::kNumTrackParams] = {
            "PTCH", "STRT", "LEN", "VOL", "PAN", "ATK", "DEC", "SUS", "REL", "GATE", "LOOP", "SLIC", "TSTR", "RATE",
            "TYPE", "FREQ", "RESO", "ENV", "FATK", "FDEC", "LOWF", "LOWG", "MIDF", "MIDG", "HIF", "HIG",
            "SPD1", "MUL1", "DEP1", "DST1", "WAV1", "TRG1", "PHS1",
            "SPD2", "MUL2", "DEP2", "DST2", "WAV2", "TRG2", "PHS2",
            "SPD3", "MUL3", "DEP3", "DST3", "WAV3", "TRG3", "PHS3",
            "DS1", "DS2", "DS3", "DS4", "DS5", "DS6", "DS7", "DS8",
            "DS9", "DS10", "DS11", "DS12", "DS13", "DS14", "DS15", "DS16",
            "TYP1", "F1A", "F1B", "F1C", "F1D", "F1E", "F1F",
            "TYP2", "F2A", "F2B", "F2C", "F2D", "F2E", "F2F",
            "IN", "QNT", "MON", "GAIN",
            "SMPL", "FRZ", "IN", "RLEN", "QREC",
            "RMOD",
            "TRIG", "LOOP", "FIN", "FOUT", "SRC3", "AB", "QPL", "DIR", "LEN", "OP",
            "SEND",
            "HCUT", "SEND",
            "RTRG", "RTIM",
            "IVOL", "IN2", "IVL2",
        "TCNT",
            "SLEN",
            "NOTE", "VEL", "LEN", "NOT2", "NOT3", "NOT4",
            "TRAN", "LEG", "MODE", "SPD", "RNGE", "NLEN",
            "PB", "AT", "CC1", "CC2", "CC3", "CC4", "CC5", "CC6", "CC7", "CC8", "CC9", "CC10",
            "CHAN", "BANK", "PROG", "SBNK",
            "ALEN", "SCAL", "ROOT", "MASK",
            "AS1", "AS2", "AS3", "AS4", "AS5", "AS6", "AS7", "AS8", "AS9", "AS10", "AS11", "AS12", "AS13", "AS14", "AS15", "AS16",
            "CC#1", "CC#2", "CC#3", "CC#4", "CC#5", "CC#6", "CC#7", "CC#8", "CC#9", "CC#10",
        };

        // Noms complets (écran de la façade), dans l'ordre de ParamId.
        constexpr const char* kLongNames[model::kNumTrackParams] = {
            "PITCH", "START", "LENGTH", "VOLUME", "PAN", "ATTACK",
            "DECAY", "SUSTAIN", "RELEASE", "GATE", "LOOP", "SLICE",
            "STRETCH", "RATE", "FILTER TYPE", "FREQUENCY", "RESONANCE", "ENV DEPTH",
            "FILTER ATTACK", "FILTER DECAY", "LOW FREQ", "LOW GAIN", "MID FREQ", "MID GAIN",
            "HIGH FREQ", "HIGH GAIN", "LFO1 SPEED", "LFO1 MULT", "LFO1 DEPTH", "LFO1 DEST",
            "LFO1 WAVE", "LFO1 TRIG", "LFO1 PHASE", "LFO2 SPEED", "LFO2 MULT", "LFO2 DEPTH",
            "LFO2 DEST", "LFO2 WAVE", "LFO2 TRIG", "LFO2 PHASE", "LFO3 SPEED", "LFO3 MULT",
            "LFO3 DEPTH", "LFO3 DEST", "LFO3 WAVE", "LFO3 TRIG", "LFO3 PHASE", "DESIGN STEP 1",
            "DESIGN STEP 2", "DESIGN STEP 3", "DESIGN STEP 4", "DESIGN STEP 5", "DESIGN STEP 6", "DESIGN STEP 7",
            "DESIGN STEP 8", "DESIGN STEP 9", "DESIGN STEP 10", "DESIGN STEP 11", "DESIGN STEP 12", "DESIGN STEP 13",
            "DESIGN STEP 14", "DESIGN STEP 15", "DESIGN STEP 16", "FX1 TYPE", "FX1 A", "FX1 B",
            "FX1 C", "FX1 D", "FX1 E", "FX1 F", "FX2 TYPE", "FX2 A",
            "FX2 B", "FX2 C", "FX2 D", "FX2 E", "FX2 F", "INPUT",
            "QUANTIZE", "MONITOR", "LOOP GAIN", "SAMPLE LOCK", "FREEZE", "REC INPUT",
            "REC LENGTH", "REC QUANT", "RATE MODE", "REC TRIG", "REC LOOP", "FADE IN",
            "FADE OUT", "REC SOURCE 3", "MONITOR LEVEL", "PLAY QUANT", "DIRECTION", "LOOP LENGTH",
            "OPERATION", "DELAY SEND", "HIGH CUT", "REVERB SEND", "RETRIG", "RETRIG TIME",
            "INPUT VOLUME", "INPUT 2", "INPUT 2 VOLUME", "TRIG COUNT", "SLICE COUNT", "NOTE",
            "VELOCITY", "LENGTH", "NOTE 2", "NOTE 3", "NOTE 4", "TRANSPOSE",
            "LEGATO", "MODE", "SPEED", "RANGE", "NOTE LENGTH", "PITCH BEND",
            "AFTERTOUCH", "CC 1", "CC 2", "CC 3", "CC 4", "CC 5",
            "CC 6", "CC 7", "CC 8", "CC 9", "CC 10", "CHANNEL",
            "BANK", "PROGRAM", "SUB BANK", "ARP LENGTH", "SCALE", "ROOT",
            "MASK", "ARP STEP 1", "ARP STEP 2", "ARP STEP 3", "ARP STEP 4", "ARP STEP 5",
            "ARP STEP 6", "ARP STEP 7", "ARP STEP 8", "ARP STEP 9", "ARP STEP 10", "ARP STEP 11",
            "ARP STEP 12", "ARP STEP 13", "ARP STEP 14", "ARP STEP 15", "ARP STEP 16", "CC NUMBER 1",
            "CC NUMBER 2", "CC NUMBER 3", "CC NUMBER 4", "CC NUMBER 5", "CC NUMBER 6", "CC NUMBER 7",
            "CC NUMBER 8", "CC NUMBER 9", "CC NUMBER 10",
        };

        // Un nom oublié ferait planter l'affichage du réglage : le compilateur le vérifie.
        static_assert (kShortNames[model::kNumTrackParams - 1] != nullptr);
    }

    int pageKey (int page) noexcept
    {
        if (page >= 0 && page < kNumParamPages)
            return page;

        if (page == kTrigPage)
            return kAmpPage;

        if (page == kMidiNotePage || page == kMidiSetupPage)
            return kSrcPage;

        if (page == kMidiArpPage || page == kMidiArpSetupPage)
            return kAmpPage;

        if (page >= kMidiCtrl1Page && page < kMidiCtrl1SetupPage + 2)
            return kFx1Page + ((page - kMidiCtrl1Page) & 1);

        if (page == kSrcSetupPage || page == kRecPage || page == kRec2Page || (page >= kSrcThruPage && page <= kLiveSetupPage))
            return kSrcPage;

        if (page >= kLfo1Page && page <= kLfoDesignPage)
            return kLfoPage;

        if (page == kFx1TypePage || page == kFx1TypePage + 1)
            return kFx1Page + (page - kFx1TypePage);

        // Le filtre et l'EQ sont des choix de FX1 (onglet FX).
        return page == kAmpFilterPage || page == kAmpEqPage ? kFx1Page : -1;
    }

    bool isMidiPage (int page) noexcept
    {
        return page >= kMidiNotePage && page < kNumAllPages;
    }

    bool pageLockable (int page) noexcept
    {
        return page != kSrcSetupPage && page != kMidiSetupPage && page != kMidiArpSetupPage
               && page != kMidiCtrl1SetupPage && page != kMidiCtrl1SetupPage + 1 && page != kLiveSetupPage && ! (page >= kLfo1Page && page <= kLfoDesignPage)
               && page != kFx1TypePage && page != kFx1TypePage + 1;
    }

    const char* pageTitle (int page) noexcept
    {
        switch (page)
        {
            case kSrcSetupPage:  return "SETUP";
            case kAmpFilterPage: return "FILTER";
            case kAmpEqPage:     return "EQ";
            case kLfo1Page:      return "LFO1";
            case kLfo1Page + 1:  return "LFO2";
            case kLfo1Page + 2:  return "LFO3";
            case kLfoDesignPage: return "DESIGN";
            case kFx1TypePage:   return "TYPE1";
            case kFx1TypePage + 1: return "TYPE2";
            case kSrcThruPage:     return "THRU";
            case kSrcNeighborPage: return "NBR";
            case kSrcPickupPage:   return "LOOP";
            case kLiveSetupPage:   return "SETUP";
            case kRecPage:         return "REC1";
            case kRec2Page:        return "REC2";
            case kTrigPage:        return "TRIG";
            case kMidiNotePage:    return "NOTE";
            case kMidiSetupPage:   return "NOTE SETUP";
            case kMidiArpPage:     return "ARP";
            case kMidiArpSetupPage: return "ARP SETUP";
            case kMidiCtrl1Page:   return "CTRL1";
            case kMidiCtrl1Page + 1: return "CTRL2";
            case kMidiCtrl1SetupPage: return "CTRL1 SETUP";
            case kMidiCtrl1SetupPage + 1: return "CTRL2 SETUP";
            default:             return nullptr;
        }
    }

    int machinePage (int page, model::MachineType machine) noexcept
    {
        if (model::isMidiMachine (machine))
        {
            switch (page)
            {
                case kSrcPage:         return kMidiNotePage;
                case kSrcSetupPage:    return kMidiSetupPage;
                case kAmpPage:         return kMidiArpPage;
                case kTrigPage:
                case kAmpFilterPage:
                case kAmpEqPage:       return kMidiArpSetupPage;
                case kFx1Page:         return kMidiCtrl1Page;
                case kFx1Page + 1:     return kMidiCtrl1Page + 1;
                case kFx1TypePage:     return kMidiCtrl1SetupPage;
                case kFx1TypePage + 1: return kMidiCtrl1SetupPage + 1;
                default:               return page;
            }
        }

        if (! model::isLiveMachine (machine))
            return page;

        if (page == kSrcSetupPage)
            return kLiveSetupPage;

        if (page != kSrcPage)
            return page;

        if (machine == model::MachineType::Thru)
            return kSrcThruPage;

        return machine == model::MachineType::Neighbor ? kSrcNeighborPage : kSrcPickupPage;
    }

    int funcPage (int currentPage, int key) noexcept
    {
        if (key == kSrcPage)
            return currentPage == kSrcSetupPage ? kSrcPage : kSrcSetupPage;

        if (key == kAmpPage)
        {
            if (currentPage == kAmpFilterPage)
                return kAmpEqPage;

            return currentPage == kAmpEqPage ? kAmpPage : kAmpFilterPage;
        }

        if (key == kLfoPage)
        {
            if (currentPage == kLfoDesignPage)
                return kLfoPage;

            return currentPage >= kLfo1Page && currentPage < kLfoDesignPage ? currentPage + 1 : kLfo1Page;
        }

        if (key == kFx1Page || key == kFx1Page + 1)
        {
            const int typePage = kFx1TypePage + (key - kFx1Page);
            return currentPage == typePage ? key : typePage;
        }

        return -1;
    }

    namespace
    {
        constexpr model::MachineType kMachines[] = { model::MachineType::Flex, model::MachineType::Static,
                                                     model::MachineType::Thru, model::MachineType::Neighbor,
                                                     model::MachineType::Pickup, model::MachineType::Midi };
        constexpr int kNumMachineChoices = 6;
    }

    float machineToKnob (model::MachineType machine) noexcept
    {
        for (int i = 0; i < kNumMachineChoices; ++i)
            if (kMachines[i] == machine)
                return static_cast<float> (i) / static_cast<float> (kNumMachineChoices - 1);

        return 0.0f;
    }

    model::MachineType knobToMachine (float position) noexcept
    {
        const float p = position >= 0.0f ? (position <= 1.0f ? position : 1.0f) : 0.0f;
        return kMachines[static_cast<int> (p * (kNumMachineChoices - 1) + 0.5f)];
    }

    const char* machineName (model::MachineType machine) noexcept
    {
        switch (machine)
        {
            case model::MachineType::Flex:     return "FLEX";
            case model::MachineType::Static:   return "STAT";
            case model::MachineType::Thru:     return "THRU";
            case model::MachineType::Neighbor: return "NBR";
            case model::MachineType::Pickup:   return "PICK";
            case model::MachineType::Midi:     return "MIDI";
        }

        return "-";
    }

    std::optional<model::ParamId> pageParam (int page, int knob) noexcept
    {
        const int row = tableRow (page);

        if (row < 0 || knob < 0 || knob >= kParamsPerPage)
            return std::nullopt;

        const auto& slot = kPages[row][knob];
        return slot.used ? std::optional<ParamId> (slot.id) : std::nullopt;
    }

    const char* pageParamLongName (int page, int knob) noexcept
    {
        if (const auto id = pageParam (page, knob))
            return kLongNames[model::paramIndex (*id)];

        switch (pageSetupKnob (page, knob))
        {
            case SetupKnob::Slices:     return "SLICES";
            case SetupKnob::Bpm:        return "BPM";
            case SetupKnob::Machine:    return "MACHINE";
            case SetupKnob::Transients: return "TRANSIENTS";
            case SetupKnob::None:       break;
        }

        return "-";
    }

    const char* pageParamName (int page, int knob) noexcept
    {
        if (const auto id = pageParam (page, knob))
            return kShortNames[model::paramIndex (*id)];

        switch (pageSetupKnob (page, knob))
        {
            case SetupKnob::Slices: return "SLCS";
            case SetupKnob::Bpm:    return "BPM";
            case SetupKnob::Machine: return "MACH";
            case SetupKnob::Transients: return "TRES";
            case SetupKnob::None:   break;
        }

        return "-";
    }

    SetupKnob pageSetupKnob (int page, int knob) noexcept
    {
        if (page == kLiveSetupPage || page == kMidiSetupPage)
            return knob == 4 ? SetupKnob::Machine : SetupKnob::None;

        if (page != kSrcSetupPage)
            return SetupKnob::None;

        if (knob == 4)
            return SetupKnob::Machine;

        if (knob == 5)
            return SetupKnob::Transients;

        return knob == 2 ? SetupKnob::Slices : (knob == 3 ? SetupKnob::Bpm : SetupKnob::None);
    }
}
