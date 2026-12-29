#include "ProjectFormat.h"

#include <decatrack/core/model/Project.h>

#include <utility>

// Déplacement de la piste master : tout ce qu'elle porte (tranche, pas, sons et scènes des parts) passe
// sur une piste vide. Fichiers d'avant les 16 pistes (T10, la dernière d'alors, vers T16) et mode
// « Octatrack behaviour » (T16 <-> T8, model/OctaMode.h).
namespace decatrack::model::format
{
    namespace
    {
        void movePartTrack (Part& part, int from, int to)
        {
            std::swap (part.track (from), part.track (to));

            for (auto& scene : part.scenes)
            {
                if (! scene.usesTrack (from))
                    continue;

                const auto locks = scene.locks; // copie : la liste change pendant la boucle

                for (const auto& lock : locks)
                    if (lock.track == from)
                        scene.set (to, lock.param, lock.value);

                scene.removeTrack (from);
            }
        }

        bool usesTrack (const Part& part, int track)
        {
            if (! (part.track (track) == TrackSound {}))
                return true;

            for (const auto& scene : part.scenes)
                if (scene.usesTrack (track))
                    return true;

            return false;
        }
    }

    void moveMasterTrack (Project& project, int from, int to)
    {
        // Les tranches s'échangent ; le canal MIDI par défaut reste attaché au numéro de la piste.
        const auto place = [&project] (TrackConfig config, int source, int target)
        {
            if (config.midiChannel == defaultTrackMidiChannel (source))
                config.midiChannel = defaultTrackMidiChannel (target);

            project.setTrackMidiChannel (target, config.midiChannel);
            project.setTrackMidiInput (target, config.midiInput);
            project.setTrackMix (target, config.mix);
        };

        const auto moved = project.tracks[static_cast<std::size_t> (from)];
        const auto other = project.tracks[static_cast<std::size_t> (to)];
        place (moved, from, to);
        place (other, to, from);

        const auto src = static_cast<std::size_t> (from), dst = static_cast<std::size_t> (to);

        for (int b = 0; b < kNumBanks; ++b)
        {
            auto& bank = project.banks[static_cast<std::size_t> (b)];

            // Seuls les patterns et les parts concernés sont dupliqués (copy-on-write).
            for (int p = 0; p < kPatternsPerBank; ++p)
                if (const auto& tracks = project.pattern (b, p).tracks; ! (tracks[src] == tracks[dst]))
                {
                    auto& pattern = project.editPattern (b, p);
                    std::swap (pattern.tracks[src], pattern.tracks[dst]);
                }

            for (int p = 0; p < kPartsPerBank; ++p)
            {
                if (usesTrack (project.part (b, p), from))
                    movePartTrack (project.editPart (b, p), from, to);

                if (auto& saved = bank.savedParts[static_cast<std::size_t> (p)]; saved && usesTrack (saved->get(), from))
                    movePartTrack (saved->edit(), from, to);
            }
        }
    }
}
