#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <cmath>

// Page ATTR de l'éditeur de sample : GAIN, LOOP MODE, TIMESTRETCH, ORIGINAL TEMPO, TRIM LEN, LOOP LEN,
// TRIG QUANT. Le tempo et les deux longueurs sont liés : celui qu'on règle devient le réglage prioritaire
// (la flèche), les deux autres suivent (session/SampleAttributes).
namespace decatrack
{
    namespace
    {
        enum Row { kGain = 0, kLoopMode, kStretch, kTempo, kTrimLen, kLoopLen, kQuant, kNumRows };

        float clampBars (float bars) noexcept { return std::clamp (std::round (bars * 100.0f) / 100.0f, 0.01f, 256.0f); }

        juce::String quantText (int quant)
        {
            if (quant == model::kTrigQuantDirect) return "DIRECT";
            if (quant == model::kTrigQuantPattern) return "PAT.LEN";
            return juce::String (model::kTrigQuantSteps[quant - 2]) + " STP";
        }
    }

    juce::String DecaTrackEditor::attrText (int row, const model::SampleSetup& setup) const
    {
        const double seconds = sampleSeconds();

        switch (row)
        {
            case kGain:     return (setup.gainDb > 0.0f ? "+" : "") + juce::String (setup.gainDb, 1) + " dB";
            case kLoopMode: return setup.loopMode == model::LoopMode::Off ? "OFF" : (setup.loopMode == model::LoopMode::On ? "ON" : "PINGPONG");
            case kStretch:  return setup.stretchMode == model::StretchMode::Off ? "OFF" : (setup.stretchMode == model::StretchMode::Normal ? "NORMAL" : "BEAT");
            case kTempo:    return setup.bpm > 0.0f ? juce::String (setup.bpm, 2) : juce::String ("--");
            case kTrimLen:  return setup.bpm > 0.0f ? juce::String (session::trimBars (setup, seconds), 2) : juce::String ("--");
            case kLoopLen:  return setup.bpm > 0.0f ? juce::String (session::loopBars (setup, seconds), 2) : juce::String ("--");
            case kQuant:    return quantText (setup.trigQuant);
            default:        return {};
        }
    }

    float DecaTrackEditor::attrKnob (int row, const model::SampleSetup& setup) const
    {
        const double seconds = sampleSeconds();
        const auto bars = [] (float b) { return b > 0.0f ? juce::jlimit (0.0f, 1.0f, std::log2 (b / 0.25f) / 8.0f) : 0.0f; }; // 0.25..64

        switch (row)
        {
            case kGain:     return (setup.gainDb + model::kMaxSampleGainDb) / (2.0f * model::kMaxSampleGainDb);
            case kLoopMode: return (float) static_cast<int> (setup.loopMode) / 2.0f;
            case kStretch:  return (float) static_cast<int> (setup.stretchMode) / 2.0f;
            case kTempo:    return setup.bpm > 0.0f ? (setup.bpm - model::kMinSampleBpm) / (model::kMaxSampleBpm - model::kMinSampleBpm) : 0.0f;
            case kTrimLen:  return bars (session::trimBars (setup, seconds));
            case kLoopLen:  return bars (session::loopBars (setup, seconds));
            case kQuant:    return (float) setup.trigQuant / (float) (model::kNumTrigQuants - 1);
            default:        return 0.0f;
        }
    }

    // Garde le tempo pour les longueurs : sans tempo connu, 120 d'abord.
    static void needTempo (model::SampleSetup& setup) noexcept
    {
        if (setup.bpm <= 0.0f)
            setup.bpm = 120.0f;
    }

    void DecaTrackEditor::attrSetKnob (int row, float position, model::SampleSetup& setup)
    {
        const float p = juce::jlimit (0.0f, 1.0f, position);
        const double seconds = sampleSeconds();
        const float bars = 0.25f * std::exp2 (p * 8.0f);

        switch (row)
        {
            case kGain:     setup.gainDb = p * 2.0f * model::kMaxSampleGainDb - model::kMaxSampleGainDb; break;
            case kLoopMode: setup.loopMode = static_cast<model::LoopMode> (juce::roundToInt (p * 2.0f)); break;
            case kStretch:  setup.stretchMode = static_cast<model::StretchMode> (juce::roundToInt (p * 2.0f)); break;
            case kQuant:    setup.trigQuant = juce::roundToInt (p * (float) (model::kNumTrigQuants - 1)); break;

            case kTempo:
                setup.bpm = p <= 0.0f ? 0.0f : std::round ((model::kMinSampleBpm + p * (model::kMaxSampleBpm - model::kMinSampleBpm)) * 10.0f) / 10.0f;
                tempoPriority = session::TempoPriority::Tempo;
                break;

            case kTrimLen:
                needTempo (setup);
                session::setTrimBars (setup, clampBars (bars), seconds);
                tempoPriority = session::TempoPriority::TrimLength;
                break;

            case kLoopLen:
                needTempo (setup);
                session::setLoopBars (setup, clampBars (bars), seconds);
                tempoPriority = session::TempoPriority::LoopLength;
                break;

            default: break;
        }
    }

    void DecaTrackEditor::attrStep (int row, int steps, bool fine, model::SampleSetup& setup)
    {
        const double seconds = sampleSeconds();
        const auto cycle = [steps] (int value, int count) { return juce::jlimit (0, count - 1, value + steps); };

        switch (row)
        {
            case kGain:     setup.gainDb += 0.5f * (float) steps * (fine ? 1.0f : 2.0f); break;
            case kLoopMode: setup.loopMode = static_cast<model::LoopMode> (cycle (static_cast<int> (setup.loopMode), 3)); break;
            case kStretch:  setup.stretchMode = static_cast<model::StretchMode> (cycle (static_cast<int> (setup.stretchMode), 3)); break;
            case kQuant:    setup.trigQuant = cycle (setup.trigQuant, model::kNumTrigQuants); break;

            case kTempo:
                needTempo (setup);
                setup.bpm += (fine ? 0.01f : 0.1f) * (float) steps;
                tempoPriority = session::TempoPriority::Tempo;
                break;

            case kTrimLen:
                needTempo (setup);
                session::setTrimBars (setup, clampBars (session::trimBars (setup, seconds) + (fine ? 0.01f : 0.25f) * (float) steps), seconds);
                tempoPriority = session::TempoPriority::TrimLength;
                break;

            case kLoopLen:
                needTempo (setup);
                session::setLoopBars (setup, clampBars (session::loopBars (setup, seconds) + (fine ? 0.01f : 0.25f) * (float) steps), seconds);
                tempoPriority = session::TempoPriority::LoopLength;
                break;

            default: break;
        }
    }

    void DecaTrackEditor::stepSampleValue (int steps, bool fine)
    {
        if (samplePage != SamplePage::Attr || sampleSub != 0 || steps == 0)
            return;

        const int row = sampleRow;
        editSlices ([&] (model::SampleSetup& s) { attrStep (row, steps, fine, s); }, 0x5A7700u + (std::uint64_t) row);
        repaint();
    }
}
