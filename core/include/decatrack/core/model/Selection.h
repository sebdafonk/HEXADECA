#pragma once

#include "Params.h"

#include <vector>

// Pattern choisi et chaîne de patterns (module 2.8).
namespace decatrack::model
{
    // Identifiant global d'un pattern : bank * kPatternsPerBank + pattern (0 = A01).
    inline constexpr int kNumPatternIds = kNumBanks * kPatternsPerBank;

    // Nombre maximal de patterns dans une chaîne.
    inline constexpr int kMaxChainLength = 64;

    constexpr int patternId (int bank, int pattern) noexcept { return bank * kPatternsPerBank + pattern; }
    constexpr int bankOfId (int id) noexcept { return id / kPatternsPerBank; }
    constexpr int patternOfId (int id) noexcept { return id % kPatternsPerBank; }
    constexpr bool isValidPatternId (int id) noexcept { return id >= 0 && id < kNumPatternIds; }

    // Ce que le séquenceur doit jouer : un pattern, ou une chaîne jouée en boucle. Gardé dans le
    // projet (l'hôte le rappelle), mais hors de l'undo (ProjectHistory::setSelection).
    struct PatternSelection
    {
        int pattern = 0;        // identifiant global ; avec une chaîne : son premier pattern
        std::vector<int> chain; // identifiants globaux ; vide : pas de chaîne

        bool operator== (const PatternSelection&) const = default;
    };

    // Forme canonique : identifiants invalides enlevés, chaîne coupée à kMaxChainLength, une chaîne
    // d'un seul pattern devient ce pattern seul, pattern hors limites : A01.
    inline PatternSelection normalisedSelection (const PatternSelection& selection)
    {
        PatternSelection result;

        for (const int id : selection.chain)
            if (isValidPatternId (id) && static_cast<int> (result.chain.size()) < kMaxChainLength)
                result.chain.push_back (id);

        if (! result.chain.empty())
            result.pattern = result.chain.front();
        else if (isValidPatternId (selection.pattern))
            result.pattern = selection.pattern;

        if (result.chain.size() == 1)
            result.chain.clear();

        return result;
    }
}
