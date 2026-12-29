#include "ProjectFormat.h"

#include <decatrack/core/model/OctaMode.h>
#include <decatrack/core/model/PresetFormat.h>
#include <decatrack/core/model/ProjectSerializer.h>

#include <algorithm>

namespace decatrack::model
{
    namespace
    {
        using serial::ByteReader;

        // Chaque fonction lit le contenu d'un chunk. Renvoie false si les données sont corrompues
        // (chunk tronqué, champ connu trop court). Les chunks inconnus sont sautés sans erreur.

        bool readBank (ByteReader& r, Project& project, int bank)
        {
            std::uint32_t tag = 0;
            ByteReader body;

            while (r.nextChunk (tag, body))
            {
                if (tag != format::kPattern && tag != format::kPart && tag != format::kSavedPart)
                    continue;

                std::uint8_t index = 0;
                if (! body.u8 (index)) return false;

                if (tag == format::kPattern)
                {
                    Pattern ignored;
                    const bool valid = isValidBank (bank) && isValidPatternIndex (index);
                    if (! format::readPattern (body, valid ? project.editPattern (bank, index) : ignored)) return false;
                }
                else if (tag == format::kPart)
                {
                    Part ignored;
                    const bool valid = isValidBank (bank) && isValidPartIndex (index);
                    if (! format::readPart (body, valid ? project.editPart (bank, index) : ignored)) return false;
                }
                else
                {
                    Part saved = *layoutDefaultPart (project.octatrack); // ses pistes absentes du fichier
                    if (! format::readPart (body, saved)) return false;

                    if (isValidBank (bank) && isValidPartIndex (index))
                        project.banks[static_cast<std::size_t> (bank)].savedParts[index] = Cow<Part> (std::move (saved));
                }
            }

            return ! r.failed();
        }

        bool readTrackConfig (ByteReader& r, Project& project, int track)
        {
            std::uint32_t tag = 0;
            ByteReader body;

            TrackMix mix;
            bool handled = false;

            while (r.nextChunk (tag, body))
            {
                if (tag == format::kMidiChannel)
                {
                    std::uint8_t v = 0;
                    if (! body.u8 (v)) return false;
                    project.setTrackMidiChannel (track, v); // ignoré si la piste n'existe pas
                }
                else if (tag == format::kMidiInput)
                {
                    std::uint8_t v = 0;
                    if (! body.u8 (v)) return false;
                    project.setTrackMidiInput (track, v != 0);
                }
                else if (! format::readTrackMixChunk (tag, body, mix, handled))
                    return false;
            }

            project.setTrackMix (track, mix); // ignoré si la piste n'existe pas

            return ! r.failed();
        }

        // Réserve de presets : un preset illisible est laissé de côté.
        bool readPool (ByteReader& r, Project& project)
        {
            std::uint32_t tag = 0;
            ByteReader body;

            while (r.nextChunk (tag, body))
            {
                if (tag != format::kPoolPreset)
                    continue;

                std::string encoded;
                if (! body.string (encoded, format::kMaxPoolPresetBytes)) return false;

                const auto* bytes = reinterpret_cast<const std::uint8_t*> (encoded.data());

                if (project.pool->size() < static_cast<std::size_t> (kMaxPoolPresets))
                    if (auto preset = decodePreset ({ bytes, encoded.size() }, {}))
                        project.pool.edit().push_back (std::move (*preset));
            }

            return ! r.failed();
        }

        // Piste master des fichiers d'avant les 16 pistes (MTRK sans numéro de piste) : T10.
        constexpr int kTenTrackMaster = 9;

        bool readProject (ByteReader& r, Project& project)
        {
            bool tenTrackMaster = false;
            std::uint32_t tag = 0;
            ByteReader body;
            PatternSelection selection;

            while (r.nextChunk (tag, body))
            {
                if (tag == format::kName)
                {
                    if (! body.string (project.name)) return false;
                }
                else if (tag == format::kSelectedPattern)
                {
                    std::uint16_t id = 0;
                    if (! body.u16 (id)) return false;
                    selection.pattern = id;
                }
                else if (tag == format::kSampleFolder)
                {
                    std::string folder;
                    if (! body.string (folder)) return false;
                    project.sampleFolders.push_back (std::move (folder));
                }
                else if (tag == format::kMasterTrack)
                {
                    std::uint8_t on = 0;
                    if (! body.u8 (on)) return false;
                    project.masterTrack = on != 0;
                    tenTrackMaster = on != 0 && body.remaining() == 0;
                }
                else if (tag == format::kOctaMode)
                {
                    std::uint8_t on = 0;
                    if (! body.u8 (on)) return false;
                    applyOctaLayout (project, on != 0); // avant les banks : le projet est encore vierge

                    std::uint8_t fromLast = 0; // absent : la master ne venait pas de la dernière piste
                    if (body.remaining() > 0 && ! body.u8 (fromLast)) return false;
                    project.octaMasterFromLast = on != 0 && fromLast != 0;
                }
                else if (tag == format::kTempoMode)
                {
                    std::uint8_t mode = 0;
                    if (! body.u8 (mode)) return false;
                    project.patternTempo = mode != 0;
                }
                else if (tag == format::kTempoSync)
                {
                    std::uint8_t sync = 0;
                    if (! body.u8 (sync)) return false;
                    project.tempoSync = sync != 0;
                }
                else if (tag == format::kChain)
                {
                    while (body.remaining() >= 2)
                    {
                        std::uint16_t id = 0;
                        if (! body.u16 (id)) return false;
                        selection.chain.push_back (id);
                    }
                }
                else if (tag == format::kTempo)
                {
                    double bpm = 0.0;
                    if (! body.f64 (bpm)) return false;
                    project.setTempo (bpm);
                }
                else if (tag == format::kCrossfader)
                {
                    float position = 0.0f;
                    if (! body.f32 (position)) return false;
                    project.setCrossfader (position);
                }
                else if (tag == format::kSceneMute)
                {
                    std::uint8_t flags = 0;
                    if (! body.u8 (flags)) return false;
                    project.sceneMute = { (flags & 1) != 0, (flags & 2) != 0 };
                }
                else if (tag == format::kMasterLevel)
                {
                    float db = 0.0f;
                    if (! body.f32 (db)) return false;
                    project.setMasterLevel (db);
                }
                else if (tag == format::kCueLevel)
                {
                    float db = 0.0f;
                    if (! body.f32 (db)) return false;
                    project.setCueLevel (db);
                }
                else if (tag == format::kInputGain || tag == format::kInputDirect)
                {
                    bool handled = false;
                    if (! format::readInputChunk (tag, body, project, handled)) return false;
                }
                else if (tag == format::kCuePost)
                {
                    std::uint8_t flag = 0;
                    if (! body.u8 (flag)) return false;
                    project.cuePostFader = flag != 0;
                }
                else if (tag == format::kPool)
                {
                    if (! readPool (body, project)) return false;
                }
                else if (tag == format::kSampleFile)
                {
                    if (! format::readSampleFile (body, project)) return false;
                }
                else if (tag == format::kSampleSetup)
                {
                    if (! format::readSampleSetup (body, project)) return false;
                }
                else if (tag == format::kTransientDb)
                {
                    if (! format::readTransientDb (body, project)) return false;
                }
                else if (tag == format::kSampleAttributes)
                {
                    if (! format::readSampleAttributes (body, project)) return false;
                }
                else if (tag == format::kSlicePoints)
                {
                    if (! format::readSlicePoints (body, project)) return false;
                }
                else if (tag == format::kTrack || tag == format::kBank)
                {
                    std::uint8_t index = 0;
                    if (! body.u8 (index)) return false;

                    const bool ok = tag == format::kTrack ? readTrackConfig (body, project, index)
                                                          : readBank (body, project, index);
                    if (! ok) return false;
                }
            }

            if (tenTrackMaster) // après la lecture : ses pistes et ses banks sont là
                format::moveMasterTrack (project, kTenTrackMaster, kMasterTrack);

            project.setSelection (selection); // identifiants invalides ignorés

            return ! r.failed();
        }

        // Conversion d'un projet lu dans une version plus ancienne du format.
        // Version 1 : format initial, rien à faire. Ajouter ici un cas par nouvelle version.
        void migrateProject (Project&, std::uint32_t /*fromVersion*/) {}
    }

    LoadResult loadProject (std::span<const std::uint8_t> bytes)
    {
        LoadResult result;
        ByteReader r (bytes);

        std::uint32_t magic = 0;

        if (! r.u32 (magic) || magic != format::kMagic)
        {
            result.error = LoadError::NotAProject;
            return result;
        }

        if (! r.u32 (result.fileVersion) || result.fileVersion == 0)
        {
            result.error = LoadError::Corrupt;
            return result;
        }

        if (result.fileVersion > kProjectFormatVersion)
        {
            result.error = LoadError::NewerVersion;
            return result;
        }

        Project project;

        if (! readProject (r, project))
        {
            result.error = LoadError::Corrupt;
            return result;
        }

        migrateProject (project, result.fileVersion);
        result.project = std::move (project);
        return result;
    }
}
