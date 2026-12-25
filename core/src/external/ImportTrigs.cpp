#include "ImportContext.h"

#include <array>

// Condition, micro-timing et répétitions d'un trig : 2 octets par pas à la fin du bloc de piste.
// Codage établi sur les fichiers de l'utilisateur (fichiers de version 22 et 23) :
//   octet 0 : bits 7..5 répétitions, bits 4..0 = poids forts du décalage ;
//   octet 1 : bit 7 = poids faible du décalage, bits 6..0 = condition.
// Décalage sur 6 bits signés, en 1/24 de pas (sens supposé : positif = en retard).
// Condition : 0 aucune, 1..8 FILL, !FILL, PRE, !PRE, NEI, !NEI, 1ST, !1ST, 9..29 pourcentage,
// 30..64 a:b (1:2, 2:2, 1:3... 8:8).
namespace decatrack::external
{
    namespace
    {
        constexpr std::size_t kTrigSettings = 0x8a2;  // 2 octets par pas
        constexpr std::size_t kOldMicro = 0x8a2;      // anciens fichiers : 64 octets à 0...
        constexpr std::size_t kOldCounts = 0x8e2;     // ... puis 64 octets à 1
        constexpr int kFirstPercent = 9, kFirstRatio = 30, kNumConditions = 65;

        // Les pourcentages proposés par la machine (liste d'Elektron, non donnée par le manuel).
        constexpr std::array<int, kFirstRatio - kFirstPercent> kPercents {
            1, 2, 4, 6, 9, 13, 19, 25, 33, 41, 50, 59, 67, 75, 81, 87, 91, 94, 96, 98, 99 };

        model::TrigCondition conditionFromByte (int code) noexcept
        {
            using model::ConditionType;

            if (code < kFirstPercent) // même ordre que ConditionType
                return model::makeCondition (code);

            if (code < kFirstRatio)
                return model::makeCondition (static_cast<int> (ConditionType::Probability),
                                             kPercents[static_cast<std::size_t> (code - kFirstPercent)]);

            int rest = code - kFirstRatio;

            for (int b = 2; b <= model::kMaxRatio; rest -= b, ++b)
                if (rest < b)
                    return model::makeCondition (static_cast<int> (ConditionType::Ratio), rest + 1, b);

            return {};
        }
    }

    void importTrigSettings (ImportContext& context, std::span<const std::uint8_t> block, int step, model::Step& target)
    {
        auto& report = context.report;
        const auto s = static_cast<std::size_t> (step);

        if (! context.trigSettings) // anciens fichiers : codage inconnu, rien de tel vu
        {
            report.ignore ("trig conditions or micro-timing of an old file format",
                           block[kOldMicro + s] != 0 || block[kOldCounts + s] > 1 ? 1 : 0);
            return;
        }

        const std::uint8_t high = block[kTrigSettings + 2 * s], low = block[kTrigSettings + 2 * s + 1];
        const int code = low & 0x7f;
        int offset = ((high & 0x1f) << 1) | (low >> 7);
        offset = offset < 32 ? offset : offset - 64;

        if (code > 0 && code < kNumConditions)
        {
            target.condition = conditionFromByte (code);
            ++report.conditions;
        }

        if (offset >= model::kMinMicroTiming && offset <= model::kMaxMicroTiming && offset != 0)
        {
            target.setMicroTiming (offset);
            ++report.microTimings;
        }

        // TRIG COUNT : répétitions en plus du trig, sur les trigs Sample.
        if (const int repeats = high >> 5; repeats > 0 && target.trig == model::TrigType::Sample)
        {
            target.setLock (model::ParamId::TrigCount, static_cast<float> (repeats + 1));
            ++report.trigCounts;
        }
    }
}
