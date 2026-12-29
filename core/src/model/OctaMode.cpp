#include "ProjectFormat.h"

#include <decatrack/core/model/OctaMode.h>

#include <cstddef>

namespace decatrack::model
{
    namespace
    {
        TrackSound makeMidiDefault()
        {
            TrackSound sound;
            sound.machine = MachineType::Midi;
            return sound;
        }

        Part makeOctaPart()
        {
            Part part;

            for (int t = kOctaAudioTracks; t < kNumTracks; ++t)
                part.track (t).machine = MachineType::Midi;

            return part;
        }

        bool usedByScenes (const Part& part, int track) noexcept
        {
            for (const auto& scene : part.scenes)
                if (scene.usesTrack (track))
                    return true;

            return false;
        }

        // Pistes d'une part qu'au moins un pattern écrit (bit = piste, par part), pour une bank.
        std::array<unsigned, kPartsPerBank> writtenTracks (const Bank& bank) noexcept
        {
            std::array<unsigned, kPartsPerBank> written {};

            for (const auto& pattern : bank.patterns)
                for (int t = kOctaAudioTracks; t < kNumTracks; ++t)
                    for (const auto& step : pattern->tracks[static_cast<std::size_t> (t)].steps)
                        if (! step.isDefault())
                        {
                            written[static_cast<std::size_t> (pattern->partIndex)] |= 1u << t;
                            break;
                        }

            return written;
        }

        // Rien n'a réglé ni écrit la piste, dans aucune part ni aucun pattern : elle peut recevoir la master.
        bool isFree (const Project& project, int track) noexcept
        {
            const auto index = static_cast<std::size_t> (track);
            const TrackSound blank;
            const auto isSet = [&] (const Part& part) { return ! (part.track (track) == blank) || usedByScenes (part, track); };

            for (const auto& bank : project.banks)
            {
                for (const auto& pattern : bank.patterns)
                    for (const auto& step : pattern->tracks[index].steps)
                        if (! step.isDefault())
                            return false;

                for (std::size_t p = 0; p < bank.parts.size(); ++p)
                    if (isSet (*bank.parts[p]) || (bank.savedParts[p] && isSet (**bank.savedParts[p])))
                        return false;
            }

            return true;
        }

        // La machine de la master ne joue rien, mais T8 n'accepte pas MIDI : elle y repasse en FLEX.
        void dropMidiMachine (Cow<Part>& part)
        {
            if (part->track (kOctaMasterTrack).machine == MachineType::Midi)
                part.edit().track (kOctaMasterTrack).machine = MachineType::Flex;
        }

        void moveMasterToAudio (Project& project)
        {
            format::moveMasterTrack (project, kMasterTrack, kOctaMasterTrack);
            project.octaMasterFromLast = true;

            for (auto& bank : project.banks)
                for (std::size_t p = 0; p < bank.parts.size(); ++p)
                {
                    dropMidiMachine (bank.parts[p]);

                    if (bank.savedParts[p])
                        dropMidiMachine (*bank.savedParts[p]);
                }
        }

        // Passe de « from » à « to » les pistes T9 à T16 restées vierges et sans trig.
        void convert (Cow<Part>& part, bool from, unsigned written)
        {
            for (int t = kOctaAudioTracks; t < kNumTracks; ++t)
                if ((written >> t & 1u) == 0 && part->track (t) == layoutDefaultSound (from, t)
                    && ! usedByScenes (*part, t))
                {
                    part.edit().track (t) = layoutDefaultSound (! from, t);
                }

            // Une part redevenue entièrement par défaut repartage l'instance commune.
            if (*part == *layoutDefaultPart (! from))
                part = layoutDefaultPart (! from);
        }
    }

    const TrackSound& layoutDefaultSound (bool octa, int track) noexcept
    {
        static const TrackSound audio;
        static const TrackSound midi = makeMidiDefault();
        return octa && isOctaMidiTrack (track) ? midi : audio;
    }

    const Cow<Part>& layoutDefaultPart (bool octa)
    {
        static const Cow<Part> normal;
        static const Cow<Part> octatrack { makeOctaPart() };
        return octa ? octatrack : normal;
    }

    Part conformBlankTracks (Part part, bool octa)
    {
        if (! octa)
            return part;

        const TrackSound blank;

        for (int t = kOctaAudioTracks; t < kNumTracks; ++t)
            if (part.track (t) == blank && ! usedByScenes (part, t))
                part.track (t) = layoutDefaultSound (true, t);

        return part;
    }

    void setOctaMode (Project& project, bool enabled)
    {
        if (project.octatrack == enabled)
            return;

        // Avant la répartition : la dernière piste, vidée de la master, passe alors en machine MIDI.
        if (enabled && project.masterTrack && isFree (project, kOctaMasterTrack))
            moveMasterToAudio (project);

        applyOctaLayout (project, enabled);

        if (! enabled && project.octaMasterFromLast)
        {
            if (isFree (project, kMasterTrack))
                format::moveMasterTrack (project, kOctaMasterTrack, kMasterTrack);
            else
                project.masterTrack = false; // sinon cette piste, devenue autre chose, se tairait

            project.octaMasterFromLast = false;
        }
    }

    void applyOctaLayout (Project& project, bool enabled)
    {
        if (project.octatrack == enabled)
            return;

        project.octatrack = enabled;

        for (auto& bank : project.banks)
        {
            const auto written = writtenTracks (bank);

            for (std::size_t p = 0; p < bank.parts.size(); ++p)
            {
                convert (bank.parts[p], ! enabled, written[p]);

                if (bank.savedParts[p]) // la copie de SAVE Part suit la même règle
                    convert (*bank.savedParts[p], ! enabled, written[p]);
            }
        }
    }
}
