#include "ProjectFormat.h"

#include <decatrack/core/model/Project.h>

#include <utility>

// Fichiers d'avant les 16 pistes : la piste master était T10, la dernière. Tout ce qu'elle porte (tranche,
// pas, sons et scènes des parts) passe sur la dernière piste d'aujourd'hui, qui était vide dans ces fichiers.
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
        auto config = project.tracks[static_cast<std::size_t> (from)];

        // Le canal MIDI par défaut reste attaché au numéro de la piste.
        if (config.midiChannel == defaultTrackMidiChannel (from))
            config.midiChannel = defaultTrackMidiChannel (to);

        project.setTrackMidiChannel (to, config.midiChannel);
        project.setTrackMidiInput (to, config.midiInput);
        project.setTrackMix (to, config.mix);
        project.setTrackMidiChannel (from, defaultTrackMidiChannel (from));
        project.setTrackMidiInput (from, false);
        project.setTrackMix (from, {});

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
