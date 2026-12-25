#include <decatrack/core/external/SetImport.h>

// Texte du rapport d'import.
namespace decatrack::external
{
    std::string ImportReport::text() const
    {
        const auto line = [] (int count, const char* what) { return std::to_string (count) + " " + what + "\n"; };

        std::string out = "Imported:\n";
        out += "  " + line (patterns, "pattern(s) with trigs");
        out += "  " + line (trigs, "trig(s)");
        out += "  " + line (lockTrigs, "lock trig(s) (trigless locks)");
        out += "  " + line (triglessTrigs, "trigless trig(s)");
        out += "  " + line (oneShotTrigs, "one-shot trig(s)");
        out += "  " + line (sampleLocks, "sample lock(s)");
        out += "  " + line (pitchLocks, "pitch lock(s)");
        out += "  " + line (rateLocks, "rate lock(s)");
        out += "  " + line (sliceLocks, "slice lock(s)");
        out += "  " + line (balanceLocks, "balance lock(s)");
        out += "  " + line (reverbLocks, "reverb mix lock(s)");
        out += "  " + line (ampLocks, "amp lock(s)");
        out += "  " + line (delayLocks, "delay lock(s)");
        out += "  " + line (conditions, "trig condition(s)");
        out += "  " + line (microTimings, "micro-timing(s)");
        out += "  " + line (trigCounts, "trig(s) with TRIG COUNT");
        out += "  " + line (recordTrigs, "record trig(s)");
        out += "  " + line (samples, "sample(s) in the slots");
        out += "  " + line (slicedSamples, "sample(s) with slices");

        if (! missingSamples.empty())
        {
            constexpr std::size_t kShown = 8;
            out += "\nMissing samples: " + std::to_string (missingSamples.size()) + "\n";

            for (std::size_t i = 0; i < missingSamples.size() && i < kShown; ++i)
                out += "  " + missingSamples[i] + "\n";

            if (missingSamples.size() > kShown)
                out += "  ...\n";
        }

        if (! ignored.empty())
        {
            out += "\nNot imported:\n";

            for (const auto& [what, count] : ignored)
                out += "  " + what + " : " + std::to_string (count) + "\n";
        }

        if (! notes.empty())
        {
            out += "\n";

            for (const auto& note : notes)
                out += note + "\n";
        }

        return out;
    }
}
