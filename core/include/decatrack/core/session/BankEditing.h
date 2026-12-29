#pragma once

#include "PatternEditing.h"

#include <optional>
#include <string>
#include <vector>

namespace decatrack::session
{
    // Banks, patterns, parts et chaînes vus par l'UI (module 2.8). Fonctions pures sur un Project ;
    // les modifications passent par ProjectSession::perform, le choix du pattern joué par
    // ProjectSession::select (hors de l'undo).

    constexpr int patternIdOf (PatternRef ref) noexcept { return model::patternId (ref.bank, ref.pattern); }

    constexpr PatternRef refOfId (int id) noexcept
    {
        return model::isValidPatternId (id) ? PatternRef { model::bankOfId (id), model::patternOfId (id) } : PatternRef {};
    }

    std::string bankName (int bank);   // "A".."P"
    std::string patternName (int id);  // "A01".."P16"

    // Suite en texte : "A01 A02 B03", ou "+4 B02 B03" quand elle dépasse maxShown (les derniers).
    std::string formatChain (const std::vector<int>& ids, int maxShown);

    bool patternHasTrigs (const model::Project& project, int id);
    bool bankHasTrigs (const model::Project& project, int bank);

    // Part (0..kPartsPerBank - 1, dans la bank du pattern) jouée par le pattern. true si changement.
    bool setPatternPart (model::Project& project, PatternRef ref, int part);

    // Copie d'un pattern (avec sa part, pour une bank où elle est vierge) ou d'une part.
    struct Clipboard
    {
        std::optional<model::Pattern> pattern;
        std::optional<model::Part> patternPart;
        std::optional<model::Part> part;
        std::optional<model::Scene> scene; // module 2.7 (SceneEditing.h)
        std::optional<model::Step> step;   // un pas entier : trig, p-locks, condition, micro-timing, REC
    };

    void copyPattern (const model::Project& project, PatternRef ref, Clipboard& clipboard);
    void copyPart (const model::Project& project, int bank, int part, Clipboard& clipboard);

    // Collent le contenu copié ; false sans contenu ou sans changement. pastePattern copie aussi la
    // part du pattern d'origine quand la part visée n'a jamais été réglée.
    bool pastePattern (model::Project& project, PatternRef ref, const Clipboard& clipboard);
    bool pastePart (model::Project& project, int bank, int part, const Clipboard& clipboard);

    // Mode « Octatrack behaviour » : première piste qui fait refuser le collage (ou le RELOAD Part),
    // -1 : aucun refus. pastePattern, pastePart et reloadPart refusent d'eux-mêmes.
    int pastePatternBlocker (const model::Project& project, PatternRef ref, const Clipboard& clipboard);
    int pastePartBlocker (const model::Project& project, int bank, int part, const Clipboard& clipboard);
    int reloadPartBlocker (const model::Project& project, int bank, int part);

    // Vident un pattern (il garde sa part) ou une part (sons par défaut, sans sample). true si
    // changement.
    bool clearPattern (model::Project& project, PatternRef ref);
    bool clearPart (model::Project& project, int bank, int part);

    // Un pas d'une piste, collable sur n'importe quel pas de n'importe quelle piste. paste et clear :
    // true si changement ; false aussi pour une piste ou un pas invalide, ou sans pas copié.
    void copyStep (const model::Project& project, PatternRef ref, int track, int step, Clipboard& clipboard);
    bool pasteStep (model::Project& project, PatternRef ref, int track, int step, const Clipboard& clipboard);
    bool clearStep (model::Project& project, PatternRef ref, int track, int step);

    // SAVE / RELOAD Part (module 2.12) : la part mémorise une copie de ses sons, que RELOAD remet.
    // savePart : true si la copie change. reloadPart : true si la part change ; false sans copie.
    bool savePart (model::Project& project, int bank, int part);
    bool reloadPart (model::Project& project, int bank, int part);
    bool partSaved (const model::Project& project, int bank, int part);
    bool partModified (const model::Project& project, int bank, int part); // copie faite, part changée depuis
}
