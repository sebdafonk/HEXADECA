#include <decatrack/core/session/BankEditing.h>

#include <algorithm>

namespace decatrack::session
{
    namespace
    {
        bool validRef (PatternRef ref) noexcept
        {
            return model::isValidBank (ref.bank) && model::isValidPatternIndex (ref.pattern);
        }

        bool validPart (int bank, int part) noexcept
        {
            return model::isValidBank (bank) && model::isValidPartIndex (part);
        }

        bool replacePart (model::Project& project, int bank, int part, const model::Part& content)
        {
            if (project.part (bank, part) == content)
                return false;

            project.editPart (bank, part) = content;
            return true;
        }
    }

    std::string bankName (int bank)
    {
        return std::string (1, static_cast<char> ('A' + std::clamp (bank, 0, model::kNumBanks - 1)));
    }

    std::string patternName (int id)
    {
        const auto ref = refOfId (id);
        const int number = ref.pattern + 1;
        return bankName (ref.bank) + (number < 10 ? "0" : "") + std::to_string (number);
    }

    std::string formatChain (const std::vector<int>& ids, int maxShown)
    {
        const int size = static_cast<int> (ids.size());
        const int first = std::max (size - std::max (maxShown, 1), 0);
        std::string text = first > 0 ? "+" + std::to_string (first) : std::string();

        for (int i = first; i < size; ++i)
            text += (text.empty() ? "" : " ") + patternName (ids[static_cast<std::size_t> (i)]);

        return text;
    }

    bool patternHasTrigs (const model::Project& project, int id)
    {
        if (! model::isValidPatternId (id))
            return false;

        const auto& pattern = project.pattern (model::bankOfId (id), model::patternOfId (id));

        for (const auto& track : pattern.tracks)
            for (const auto& step : track.steps)
                if (step.isActive())
                    return true;

        return false;
    }

    bool bankHasTrigs (const model::Project& project, int bank)
    {
        if (! model::isValidBank (bank))
            return false;

        for (int p = 0; p < model::kPatternsPerBank; ++p)
            if (patternHasTrigs (project, model::patternId (bank, p)))
                return true;

        return false;
    }

    bool setPatternPart (model::Project& project, PatternRef ref, int part)
    {
        if (! validRef (ref) || ! model::isValidPartIndex (part)
            || project.pattern (ref.bank, ref.pattern).partIndex == part)
            return false;

        project.editPattern (ref.bank, ref.pattern).setPartIndex (part);
        return true;
    }

    void copyPattern (const model::Project& project, PatternRef ref, Clipboard& clipboard)
    {
        if (! validRef (ref))
            return;

        clipboard.pattern = project.pattern (ref.bank, ref.pattern);
        clipboard.patternPart = project.partForPattern (ref.bank, ref.pattern);
    }

    void copyPart (const model::Project& project, int bank, int part, Clipboard& clipboard)
    {
        if (validPart (bank, part))
            clipboard.part = project.part (bank, part);
    }

    namespace
    {
        bool writeStep (model::Project& project, PatternRef ref, int track, int step, const model::Step& value)
        {
            if (! validRef (ref) || ! model::isValidTrack (track) || ! model::isValidStep (step)
                || project.pattern (ref.bank, ref.pattern).step (track, step) == value)
                return false;

            project.editPattern (ref.bank, ref.pattern).step (track, step) = value;
            return true;
        }
    }

    void copyStep (const model::Project& project, PatternRef ref, int track, int step, Clipboard& clipboard)
    {
        if (validRef (ref) && model::isValidTrack (track) && model::isValidStep (step))
            clipboard.step = project.pattern (ref.bank, ref.pattern).step (track, step);
    }

    bool pasteStep (model::Project& project, PatternRef ref, int track, int step, const Clipboard& clipboard)
    {
        return clipboard.step && writeStep (project, ref, track, step, *clipboard.step);
    }

    bool clearStep (model::Project& project, PatternRef ref, int track, int step)
    {
        return writeStep (project, ref, track, step, model::Step {});
    }

    bool pastePattern (model::Project& project, PatternRef ref, const Clipboard& clipboard)
    {
        if (! validRef (ref) || ! clipboard.pattern)
            return false;

        bool changed = false;

        if (project.pattern (ref.bank, ref.pattern) != *clipboard.pattern)
        {
            project.editPattern (ref.bank, ref.pattern) = *clipboard.pattern;
            changed = true;
        }

        const int part = clipboard.pattern->partIndex;

        if (clipboard.patternPart && project.part (ref.bank, part) == model::Part {})
            changed = replacePart (project, ref.bank, part, *clipboard.patternPart) || changed;

        return changed;
    }

    bool pastePart (model::Project& project, int bank, int part, const Clipboard& clipboard)
    {
        return validPart (bank, part) && clipboard.part && replacePart (project, bank, part, *clipboard.part);
    }

    bool clearPattern (model::Project& project, PatternRef ref)
    {
        if (! validRef (ref))
            return false;

        model::Pattern empty;
        empty.partIndex = project.pattern (ref.bank, ref.pattern).partIndex;

        if (project.pattern (ref.bank, ref.pattern) == empty)
            return false;

        project.editPattern (ref.bank, ref.pattern) = empty;
        return true;
    }

    bool clearPart (model::Project& project, int bank, int part)
    {
        return validPart (bank, part) && replacePart (project, bank, part, model::Part {});
    }

    bool savePart (model::Project& project, int bank, int part)
    {
        if (! validPart (bank, part))
            return false;

        auto& content = project.banks[static_cast<std::size_t> (bank)];
        const auto index = static_cast<std::size_t> (part);

        if (content.savedParts[index] == content.parts[index])
            return false;

        content.savedParts[index] = content.parts[index]; // partagée : la copie ne coûte rien
        return true;
    }

    bool reloadPart (model::Project& project, int bank, int part)
    {
        if (! partModified (project, bank, part))
            return false;

        auto& content = project.banks[static_cast<std::size_t> (bank)];
        const auto index = static_cast<std::size_t> (part);
        content.parts[index] = *content.savedParts[index];
        return true;
    }

    bool partSaved (const model::Project& project, int bank, int part)
    {
        return validPart (bank, part)
               && project.banks[static_cast<std::size_t> (bank)].savedParts[static_cast<std::size_t> (part)].has_value();
    }

    bool partModified (const model::Project& project, int bank, int part)
    {
        if (! partSaved (project, bank, part))
            return false;

        const auto& content = project.banks[static_cast<std::size_t> (bank)];
        const auto index = static_cast<std::size_t> (part);
        return ! (*content.savedParts[index] == content.parts[index]);
    }
}
