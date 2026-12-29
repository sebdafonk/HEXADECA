#include "ExportContext.h"
#include "ExportValues.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

// project.work : texte Latin-1 en lignes CRLF, dans l'ordre et avec les valeurs d'origine d'un projet
// neuf de la machine ; seuls les réglages que le projet porte changent.
namespace decatrack::external
{
    namespace
    {
        struct Text
        {
            std::string out;

            void line (const std::string& s = {}) { out += s + "\r\n"; }
            void set (const char* key, const std::string& value) { line (std::string (key) + "=" + value); }
            void set (const char* key, int value) { set (key, std::to_string (value)); }

            void title (const char* name)
            {
                line ("############################");
                line (std::string ("# ") + name);
                line ("############################");
                line();
            }
        };

        // Réglages d'un projet neuf (dossier PRESETS, OS 1.30D), dans l'ordre du fichier.
        struct Setting { const char* key; int value; };

        constexpr Setting kSettings[] = {
            { "WRITEPROTECTED", 0 }, { "TEMPOx24", 2880 }, { "MIDI_CLOCK_SEND", 0 }, { "MIDI_CLOCK_RECEIVE", 0 },
            { "MIDI_TRANSPORT_SEND", 0 }, { "MIDI_TRANSPORT_RECEIVE", 0 }, { "MIDI_PROGRAM_CHANGE_SEND", 0 },
            { "MIDI_PROGRAM_CHANGE_SEND_CH", -1 }, { "MIDI_PROGRAM_CHANGE_RECEIVE", 0 },
            { "MIDI_PROGRAM_CHANGE_RECEIVE_CH", -1 }, { "MIDI_TRIG_CH1", 0 }, { "MIDI_TRIG_CH2", 1 },
            { "MIDI_TRIG_CH3", 2 }, { "MIDI_TRIG_CH4", 3 }, { "MIDI_TRIG_CH5", 4 }, { "MIDI_TRIG_CH6", 5 },
            { "MIDI_TRIG_CH7", 6 }, { "MIDI_TRIG_CH8", 7 }, { "MIDI_AUTO_CHANNEL", 10 }, { "MIDI_SOFT_THRU", 0 },
            { "MIDI_AUDIO_TRK_CC_IN", 1 }, { "MIDI_AUDIO_TRK_CC_OUT", 3 }, { "MIDI_AUDIO_TRK_NOTE_IN", 1 },
            { "MIDI_AUDIO_TRK_NOTE_OUT", 3 }, { "MIDI_MIDI_TRK_CC_IN", 1 }, { "PATTERN_CHANGE_CHAIN_BEHAVIOR", 0 },
            { "PATTERN_CHANGE_AUTO_SILENCE_TRACKS", 1 }, { "PATTERN_CHANGE_AUTO_TRIG_LFOS", 0 }, { "LOAD_24BIT_FLEX", 0 },
            { "DYNAMIC_RECORDERS", 0 }, { "RECORD_24BIT", 0 }, { "RESERVED_RECORDER_COUNT", 8 },
            { "RESERVED_RECORDER_LENGTH", 16 }, { "INPUT_DELAY_COMPENSATION", 0 }, { "GATE_AB", 127 }, { "GATE_CD", 127 },
            { "GAIN_AB", 64 }, { "GAIN_CD", 64 }, { "DIR_AB", 0 }, { "DIR_CD", 0 }, { "PHONES_MIX", 64 },
            { "MAIN_TO_CUE", 0 }, { "MASTER_TRACK", 1 }, { "CUE_STUDIO_MODE", 0 }, { "MAIN_LEVEL", 64 },
            { "CUE_LEVEL", 64 }, { "METRONOME_TIME_SIGNATURE", 3 }, { "METRONOME_TIME_SIGNATURE_DENOMINATOR", 2 },
            { "METRONOME_PREROLL", 0 }, { "METRONOME_CUE_VOLUME", 32 }, { "METRONOME_MAIN_VOLUME", 0 },
            { "METRONOME_PITCH", 12 }, { "METRONOME_TONAL", 1 }, { "METRONOME_ENABLED", 0 },
        };

        void writeSettings (Text& text, const model::Project& project, bool os140)
        {
            text.line ("[SETTINGS]");

            for (const auto& [key, original] : kSettings)
            {
                const std::string name = key;
                int value = original;

                if (name == "TEMPOx24")
                    value = static_cast<int> (std::lround (std::clamp (project.tempo, 30.0, 300.0) * 24.0));
                else if (name.rfind ("MIDI_TRIG_CH", 0) == 0)
                    value = project.trackMidiChannel (name.back() - '1') - 1;
                else if (name == "GAIN_AB")
                    value = inputByte (project.inputGain[0]);
                else if (name == "GAIN_CD")
                    value = inputByte (project.inputGain[1]);
                else if (name == "DIR_AB")
                    value = unitByte (project.inputDirect[0]);
                else if (name == "DIR_CD")
                    value = unitByte (project.inputDirect[1]);
                else if (name == "MAIN_LEVEL") // l'import baisse MASTER de 6 dB sous MAIN
                    value = busByte (project.masterLevelDb + 6.0f);
                else if (name == "CUE_LEVEL")
                    value = busByte (project.cueLevelDb);

                text.set (key, value);

                if (os140 && name == "TEMPOx24")
                    text.set ("PATTERN_TEMPO_ENABLED", project.patternTempo ? 1 : 0);
            }

            if (os140)
                for (int t = 0; t < kSetTracks; ++t)
                    text.set ("TRIG_MODE_MIDI", 0);

            text.line ("[/SETTINGS]");
            text.line();
        }

        void writeStates (Text& text, const model::Project& project)
        {
            const int id = project.selection.pattern;
            const int bank = model::bankOfId (id), pattern = model::patternOfId (id);

            const auto mask = [&project] (int first, auto&& on)
            {
                int bits = 0;

                for (int t = 0; t < kSetTracks; ++t)
                    bits |= on (project.trackMix (first + t)) ? 1 << t : 0;

                return bits;
            };

            text.title ("Project States");
            text.line ("[STATES]");
            text.set ("BANK", bank);
            text.set ("PATTERN", pattern);
            text.set ("ARRANGEMENT", 0);
            text.set ("ARRANGEMENT_MODE", 0);
            text.set ("PART", project.pattern (bank, pattern).partIndex);
            text.set ("TRACK", 0);
            text.set ("TRACK_OTHERMODE", 0);
            text.set ("SCENE_A_MUTE", project.sceneMute[0] ? 1 : 0);
            text.set ("SCENE_B_MUTE", project.sceneMute[1] ? 1 : 0);
            text.set ("TRACK_CUE_MASK", mask (0, [] (const model::TrackMix& m) { return m.cue; }));
            text.set ("TRACK_MUTE_MASK", mask (0, [] (const model::TrackMix& m) { return m.mute; }));
            text.set ("TRACK_SOLO_MASK", mask (0, [] (const model::TrackMix& m) { return m.solo; }));
            text.set ("MIDI_TRACK_MUTE_MASK", mask (model::kOctaAudioTracks, [] (const model::TrackMix& m) { return m.mute; }));
            text.set ("MIDI_TRACK_SOLO_MASK", mask (model::kOctaAudioTracks, [] (const model::TrackMix& m) { return m.solo; }));
            text.set ("MIDI_MODE", 0);
            text.line ("[/STATES]");
            text.line();
        }

        void writeSample (Text& text, bool isStatic, int slot, const std::string& path, const model::SampleSetup& setup,
                          double tempo, int gain)
        {
            char number[8] {};
            std::snprintf (number, sizeof (number), "%03d", slot + 1);
            constexpr int kStretch[] = { 0, 2, 3 };

            text.line ("[SAMPLE]");
            text.set ("TYPE", isStatic ? "STATIC" : "FLEX");
            text.set ("SLOT", std::string (number));
            text.set ("PATH", path);
            text.set ("BPMx24", static_cast<int> (std::lround (tempo * 24.0)));
            text.set ("TSMODE", kStretch[std::clamp (static_cast<int> (setup.stretchMode), 0, 2)]);
            text.set ("LOOPMODE", static_cast<int> (setup.loopMode));
            text.set ("GAIN", std::clamp (gain + static_cast<int> (std::lround (setup.gainDb * 2.0f)), 0, 96));
            text.set ("TRIGQUANTIZATION", -1);
            text.line ("[/SAMPLE]");
            text.line();
        }
    }

    Bytes projectFile (const model::Project& project, const SamplePool& pool, bool os140)
    {
        Text text;
        text.title ("Project Settings");
        text.line ("[META]");
        text.set ("TYPE", "OCTATRACK DPS-1 PROJECT"); // identifiant du format : la machine l'exige
        text.set ("VERSION", os140 ? 19 : 17);
        text.set ("OS_VERSION", os140 ? "R0175     1.40A" : "R0166     1.30D");
        text.line ("[/META]");
        text.line();
        writeSettings (text, project, os140);
        writeStates (text, project);
        text.title ("Samples");

        // Les enregistreurs d'abord (+12 dB d'origine, voir importRecorderGains), puis les fichiers.
        for (int r = 0; r < kSetTracks; ++r)
            writeSample (text, false, kSetSlots + r, "", project.sampleSetup (model::MachineType::Flex, recorderSlot (r)),
                         std::clamp (project.tempo, 30.0, 300.0), 72);

        for (const auto& sample : pool.samples)
        {
            const auto& setup = project.sampleSetup (sample.isStatic ? model::MachineType::Static : model::MachineType::Flex,
                                                     sample.slot);
            writeSample (text, sample.isStatic, sample.slot, "../AUDIO/" + sample.name, setup,
                         setup.bpm > 0.0f ? static_cast<double> (setup.bpm) : 120.0, 48);
        }

        text.line ("############################");
        text.line();
        return { text.out.begin(), text.out.end() };
    }
}
