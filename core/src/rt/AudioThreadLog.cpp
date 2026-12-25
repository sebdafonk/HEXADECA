#include "decatrack/core/rt/AudioThreadLog.h"

#include <cmath>
#include <cstdio>
#include <string_view>

namespace decatrack::rt
{
    namespace
    {
        void appendValue (std::string& out, double value)
        {
            char buffer[64];

            if (std::isfinite (value) && value == std::floor (value) && std::abs (value) < 1.0e15)
                std::snprintf (buffer, sizeof (buffer), "%lld", static_cast<long long> (value));
            else
                std::snprintf (buffer, sizeof (buffer), "%g", value);

            out += buffer;
        }
    }

    std::string formatLogEntry (const LogEntry& entry)
    {
        std::string out;

        if (entry.text == nullptr)
            return out;

        const std::string_view text (entry.text);
        int nextValue = 0;

        for (std::size_t i = 0; i < text.size(); ++i)
        {
            if (text[i] == '{' && i + 1 < text.size() && text[i + 1] == '}')
            {
                if (nextValue < entry.numValues)
                    appendValue (out, entry.values[nextValue++]);
                else
                    out += "{}";

                ++i;
                continue;
            }

            out += text[i];
        }

        // Valeurs sans « {} » correspondant : ajoutées à la fin pour ne rien perdre.
        while (nextValue < entry.numValues)
        {
            out += ' ';
            appendValue (out, entry.values[nextValue++]);
        }

        return out;
    }
}
