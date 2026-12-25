#pragma once

#include "../model/Project.h"

#include <array>
#include <cstdint>

// Suite de patterns jouée par le séquenceur (module 2.8) : un pattern seul, ou une chaîne.
//
// La position est comptée en unités entières de 1/kUnitsPerQuarter de noire depuis l'ancre de la
// suite : tous les pas, à toutes les échelles, tombent sur une unité entière, et les frontières
// entre patterns sont donc exactes. La suite boucle : la position dans une chaîne est une fonction
// de la position musicale seule. Thread audio : noexcept, sans allocation.
namespace decatrack::seq
{
    inline constexpr std::int64_t kUnitsPerQuarter = 24;

    // Durée d'un pas en unités, d'après l'échelle (x1 : 6).
    int stepUnits (model::PatternScale scale) noexcept;

    // Durée d'un passage du pattern en unités (model::Pattern::playSteps pas à son échelle).
    int patternUnits (const model::Pattern& pattern) noexcept;

    struct Playlist
    {
        std::array<std::uint16_t, model::kMaxChainLength> ids {}; // identifiants globaux de patterns
        int count = 1;

        static Playlist single (int patternId) noexcept; // identifiant invalide : A01
        static Playlist from (const model::PatternSelection& selection) noexcept;

        int at (int entry) const noexcept { return ids[static_cast<std::size_t> (entry)]; }
        bool operator== (const Playlist& other) const noexcept;
    };

    struct StepPosition
    {
        int patternId = 0;
        int entry = 0;           // rang dans la suite, 0..count-1
        std::int64_t cycle = 0;  // passages complets de la suite depuis l'ancre
        int local = 0;           // pas dans l'entrée, 0..longueur du pattern - 1
        std::int64_t entryUnit = 0; // début de l'entrée, en unités depuis l'ancre
        std::int64_t tick = 0;   // pas absolu du pattern : ses passages précédents x pas par passage + local
        std::int64_t passes = 0; // passages précédents de ce pattern dans la suite (cycles compris)
        std::int64_t into = 0;   // unités écoulées dans l'entrée
        bool onStep = false;     // l'instant tombe sur un pas
        bool entryStart = false; // début d'une entrée (la précédente vient de finir)
    };

    const model::Pattern& patternOfId (const model::Project& project, int patternId) noexcept;

    // units : position depuis l'ancre (négative avant elle). Un pattern présent plusieurs fois dans
    // la chaîne compte ses passages d'une entrée à l'autre (polymétrie, conditions a:b et 1ST).
    StepPosition locate (const Playlist& list, const model::Project& project, std::int64_t units) noexcept;

    // Premier tick que le pattern patternId joue à partir de start (condition 1ST). stepUnitsOfTrack : durée du
    // pas de la piste en unités (0 : celle du pattern), pour une piste qui a sa propre vitesse.
    std::int64_t firstTickSince (const Playlist& list, const model::Project& project,
                                 const StepPosition& start, int patternId, int stepUnitsOfTrack = 0) noexcept;

    // Pas d'une piste à cet instant, à sa vitesse (Pattern::trackScale) : false si l'instant ne tombe pas sur un
    // de ses pas. Pour une piste qui suit l'échelle du pattern, tick == at.tick.
    bool trackTickAt (const StepPosition& at, const model::Pattern& pattern, int track, std::int64_t& tick) noexcept;
    // Pas par passage du pattern, comptés à la vitesse de la piste.
    std::int64_t trackStepsPerPass (const model::Pattern& pattern, int track) noexcept;
}
