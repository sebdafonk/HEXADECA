#include <decatrack/core/session/KnobText.h>

#include <cmath>
#include <cstdlib>

namespace decatrack::session
{
    namespace
    {
        constexpr int kPositions = 20000; // plus fin que le plus fin des affichages

        std::string normalise (std::string_view text)
        {
            std::string result;

            for (const char c : text)
                if (c != ' ' && c != '\t')
                    result += c == ',' ? '.' : (c >= 'A' && c <= 'Z' ? static_cast<char> (c - 'A' + 'a') : c);

            return result;
        }

        bool isDigit (char c) noexcept { return c >= '0' && c <= '9'; }

        // Nombre d'un texte normalisé, dans l'unité de base (ms, Hz). Les rapports (« 1/8 ») et les
        // noms (« f1a ») n'en sont pas.
        std::optional<double> numberOf (const std::string& text)
        {
            if (text == "c") // pan au centre
                return 0.0;

            if (text.find ('/') != std::string::npos)
                return std::nullopt;

            std::size_t start = 0;
            double sign = 1.0;

            for (const std::string_view prefix : { "bpmx", "fixx", "x", "l", "r" })
                if (text.compare (0, prefix.size(), prefix) == 0)
                {
                    start = prefix.size();
                    sign = prefix == "l" ? -1.0 : 1.0;
                    break;
                }

            const char* first = text.c_str() + start;
            const char* digits = first + (*first == '+' || *first == '-' ? 1 : 0);

            if (! isDigit (*digits) && ! (*digits == '.' && isDigit (digits[1])))
                return std::nullopt;

            char* end = nullptr;
            const double value = std::strtod (first, &end);
            const std::string_view unit (end);
            const double scale = unit == "s" || unit == "k" || unit == "khz" ? 1000.0 : 1.0;
            return sign * value * scale;
        }
    }

    std::optional<float> knobFromText (const std::function<std::string (float)>& textAt, std::string_view typed)
    {
        const auto wanted = normalise (typed);

        if (wanted.empty())
            return std::nullopt;

        const auto position = [] (int i) { return static_cast<float> (i) / static_cast<float> (kPositions); };

        // Milieu de la première suite de positions qui conviennent aussi bien.
        const auto middle = [&] (const auto& score) -> std::optional<float>
        {
            double best = HUGE_VAL;
            int first = -1, last = -1;

            for (int i = 0; i <= kPositions; ++i)
            {
                const double s = score (normalise (textAt (position (i))));

                if (s < best)
                {
                    best = s;
                    first = last = i;
                }
                else if (s == best && first >= 0 && last == i - 1)
                    last = i;
            }

            return first < 0 ? std::nullopt : std::optional<float> (position ((first + last) / 2));
        };

        // Aux extrémités, la borne exacte : « 1 » et « 1.00 » donnent 1, pas 0,9975.
        const auto first = normalise (textAt (0.0f)), last = normalise (textAt (1.0f));

        if (wanted == first)
            return 0.0f;

        if (wanted == last)
            return 1.0f;

        if (const auto exact = middle ([&] (const std::string& shown) { return shown == wanted ? 0.0 : HUGE_VAL; }))
            return exact;

        const auto number = numberOf (wanted);

        if (! number)
            return std::nullopt;

        if (const auto high = numberOf (last); high && *number >= *high)
            return 1.0f;

        if (const auto low = numberOf (first); low && *number <= *low)
            return 0.0f;

        return middle ([&] (const std::string& shown)
        {
            const auto value = numberOf (shown);
            return value ? std::abs (*value - *number) : HUGE_VAL;
        });
    }
}
