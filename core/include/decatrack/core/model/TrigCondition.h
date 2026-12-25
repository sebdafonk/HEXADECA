#pragma once

#include <cstdint>

namespace decatrack::model
{
    // Condition d'un trig (module 2.2) : le trig (Sample ou Lock) ne joue que si elle est vraie.
    // Évaluée par seq::ConditionState au moment où le trig tombe. Valeurs écrites dans les
    // fichiers : ne pas renuméroter.
    enum class ConditionType : std::uint8_t
    {
        None = 0,        // joue toujours
        Fill = 1,        // FILL : seulement en mode Fill
        NotFill = 2,     // !FILL : seulement hors mode Fill
        Pre = 3,         // PRE : la dernière condition évaluée sur la piste était vraie
        NotPre = 4,      // !PRE
        Neighbor = 5,    // NEI : la dernière condition évaluée sur la piste voisine (précédente) était vraie
        NotNeighbor = 6, // !NEI
        First = 7,       // 1ST : premier tour de la piste depuis le départ (ou un saut) de la lecture
        NotFirst = 8,    // !1ST
        Probability = 9, // a % de chances (a = 1..99)
        Ratio = 10,      // a:b : joue au a-ième tour de la piste sur b (b = 2..kMaxRatio, a = 1..b)
    };

    inline constexpr int kNumConditionTypes = 11;
    inline constexpr int kMaxRatio = 8;

    struct TrigCondition
    {
        ConditionType type = ConditionType::None;
        std::uint8_t a = 0; // Probability : %, Ratio : tour joué (1..b) ; 0 sinon
        std::uint8_t b = 0; // Ratio : nombre de tours (2..kMaxRatio) ; 0 sinon

        bool isNone() const noexcept { return type == ConditionType::None; }

        bool operator== (const TrigCondition&) const = default;
    };

    // Condition valide et normalisée (a, b à 0 quand ils ne servent pas), ou None si les valeurs
    // sont hors limites ou le type inconnu.
    TrigCondition makeCondition (int type, int a = 0, int b = 0) noexcept;

    // Liste ordonnée de toutes les conditions proposées par l'UI : aucune, FILL, !FILL, PRE, !PRE,
    // NEI, !NEI, 1ST, !1ST, probabilités (1 % à 99 %), puis 1:2, 2:2, 1:3... 8:8.
    int numConditionChoices() noexcept;
    TrigCondition conditionChoice (int index) noexcept;  // index borné à la liste
    int conditionChoiceIndex (TrigCondition condition) noexcept; // 0 si absente de la liste

    // Nom court ASCII : "-", "FILL", "!FILL", "PRE", "!PRE", "NEI", "!NEI", "1ST", "!1ST", "25%", "1:2".
    // Écrit dans buffer (au moins 8 octets), terminé par 0. Renvoie buffer.
    const char* conditionName (TrigCondition condition, char* buffer, int size) noexcept;

    // Micro-timing d'un pas : décalage en 1/kMicroTimingDivisions de pas, de kMinMicroTiming
    // (en avance) à kMaxMicroTiming (en retard).
    inline constexpr int kMicroTimingDivisions = 24;
    inline constexpr int kMinMicroTiming = -23;
    inline constexpr int kMaxMicroTiming = 23;
}
