#include <decatrack/core/model/TrigCondition.h>

#include <array>
#include <cstdio>

namespace decatrack::model
{
    namespace
    {
        // Probabilités proposées par l'UI (%).
        constexpr std::array<std::uint8_t, 19> kProbabilities { 1, 2, 5, 10, 15, 20, 25, 33, 40, 50,
                                                                60, 67, 75, 80, 85, 90, 95, 98, 99 };

        constexpr int kNumSimple = 9; // None .. NotFirst
        constexpr int kNumProbabilities = static_cast<int> (kProbabilities.size());
        constexpr int kNumRatios = (kMaxRatio * (kMaxRatio + 1)) / 2 - 1; // b = 2..8, a = 1..b : 35

        const char* const kSimpleNames[kNumSimple] = { "-", "FILL", "!FILL", "PRE", "!PRE", "NEI", "!NEI", "1ST", "!1ST" };
    }

    TrigCondition makeCondition (int type, int a, int b) noexcept
    {
        TrigCondition c;

        if (type <= 0 || type >= kNumConditionTypes)
            return c;

        const auto t = static_cast<ConditionType> (type);

        if (t == ConditionType::Probability)
        {
            if (a < 1 || a > 99)
                return c;

            c.a = static_cast<std::uint8_t> (a);
        }
        else if (t == ConditionType::Ratio)
        {
            if (b < 2 || b > kMaxRatio || a < 1 || a > b)
                return c;

            c.a = static_cast<std::uint8_t> (a);
            c.b = static_cast<std::uint8_t> (b);
        }

        c.type = t;
        return c;
    }

    int numConditionChoices() noexcept
    {
        return kNumSimple + kNumProbabilities + kNumRatios;
    }

    TrigCondition conditionChoice (int index) noexcept
    {
        if (index <= 0)
            return {};

        if (index >= numConditionChoices())
            index = numConditionChoices() - 1;

        if (index < kNumSimple)
            return makeCondition (index);

        index -= kNumSimple;

        if (index < kNumProbabilities)
            return makeCondition (static_cast<int> (ConditionType::Probability), kProbabilities[static_cast<std::size_t> (index)]);

        index -= kNumProbabilities;

        for (int b = 2; b <= kMaxRatio; ++b)
        {
            if (index < b)
                return makeCondition (static_cast<int> (ConditionType::Ratio), index + 1, b);

            index -= b;
        }

        return {};
    }

    int conditionChoiceIndex (TrigCondition condition) noexcept
    {
        for (int i = 0; i < numConditionChoices(); ++i)
            if (conditionChoice (i) == condition)
                return i;

        return 0;
    }

    const char* conditionName (TrigCondition condition, char* buffer, int size) noexcept
    {
        if (buffer == nullptr || size <= 0)
            return "";

        const int type = static_cast<int> (condition.type);

        if (condition.type == ConditionType::Probability)
            std::snprintf (buffer, static_cast<std::size_t> (size), "%d%%", condition.a);
        else if (condition.type == ConditionType::Ratio)
            std::snprintf (buffer, static_cast<std::size_t> (size), "%d:%d", condition.a, condition.b);
        else
            std::snprintf (buffer, static_cast<std::size_t> (size), "%s", type >= 0 && type < kNumSimple ? kSimpleNames[type] : "-");

        return buffer;
    }
}
