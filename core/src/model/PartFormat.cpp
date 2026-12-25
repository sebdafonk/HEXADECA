#include "ProjectFormat.h"

#include <decatrack/core/model/Project.h>

// Contenu d'un chunk PART ou SPRT : sons des pistes (TSND) et scènes (SCSL, SCLK ; module 2.7).
namespace decatrack::model::format
{
    namespace
    {
        using serial::ByteReader;
        using serial::ByteWriter;

        std::uint8_t byte (int v) noexcept { return static_cast<std::uint8_t> (v); }

        // ---- Écriture -------------------------------------------------------------------------

        void writeTrackSound (ByteWriter& w, const TrackSound& sound)
        {
            {
                const auto m = w.beginChunk (kMachine);
                w.u8 (static_cast<std::uint8_t> (sound.machine));
                w.endChunk (m);
            }
            {
                const auto m = w.beginChunk (kSampleSlot);
                w.i32 (sound.sampleSlot);
                w.endChunk (m);
            }

            for (int p = 0; p < kNumTrackParams; ++p)
            {
                const auto m = w.beginChunk (kParam);
                w.u16 (static_cast<std::uint16_t> (p));
                w.f32 (sound.params[static_cast<std::size_t> (p)]);
                w.endChunk (m);
            }
        }

        // Seulement hors défaut : une part sans scène s'écrit comme avant le module 2.7.
        void writeScenes (ByteWriter& w, const Part& part)
        {
            if (part.sideScene != kDefaultSideScene)
            {
                const auto m = w.beginChunk (kSideScenes);

                for (const int scene : part.sideScene)
                    w.u8 (byte (scene));

                w.endChunk (m);
            }

            for (int s = 0; s < kNumScenes; ++s)
                for (const auto& lock : part.scene (s).locks)
                {
                    const auto m = w.beginChunk (kSceneLock);
                    w.u8 (byte (s));
                    w.u8 (lock.track);
                    w.u16 (static_cast<std::uint16_t> (lock.param));
                    w.f32 (lock.value);
                    w.endChunk (m);
                }
        }

        // ---- Lecture : false si les données sont corrompues -------------------------------------

        bool readTrackSound (ByteReader& r, TrackSound& sound)
        {
            std::uint32_t tag = 0;
            ByteReader body;

            while (r.nextChunk (tag, body))
            {
                if (tag == kMachine)
                {
                    std::uint8_t v = 0;
                    if (! body.u8 (v)) return false;
                    if (v < kNumMachineTypes) sound.machine = static_cast<MachineType> (v);
                }
                else if (tag == kSampleSlot)
                {
                    std::int32_t v = 0;
                    if (! body.i32 (v)) return false;
                    sound.sampleSlot = v >= -1 ? v : -1;
                }
                else if (tag == kParam)
                {
                    std::uint16_t id = 0;
                    float value = 0.0f;
                    if (! body.u16 (id) || ! body.f32 (value)) return false;
                    if (isValidParam (id)) sound.setParam (static_cast<ParamId> (id), value);
                }
            }

            return ! r.failed();
        }

        bool readSideScenes (ByteReader& r, Part& part)
        {
            for (auto& scene : part.sideScene)
            {
                std::uint8_t v = 0;
                if (! r.u8 (v)) return false;
                if (isValidScene (v)) scene = v;
            }

            return true;
        }

        bool readSceneLock (ByteReader& r, Part& part)
        {
            std::uint8_t scene = 0, track = 0;
            std::uint16_t id = 0;
            float value = 0.0f;

            if (! r.u8 (scene) || ! r.u8 (track) || ! r.u16 (id) || ! r.f32 (value))
                return false;

            if (isValidScene (scene) && isValidParam (id))
                part.scene (scene).set (track, static_cast<ParamId> (id), value); // piste invalide : rien

            return true;
        }
    }

    void writePart (ByteWriter& w, const Part& part)
    {
        const TrackSound defaultSound;

        for (int t = 0; t < kNumTracks; ++t)
        {
            const auto& sound = part.track (t);

            if (sound == defaultSound)
                continue;

            const auto m = w.beginChunk (kTrackSound);
            w.u8 (byte (t));
            writeTrackSound (w, sound);
            w.endChunk (m);
        }

        writeScenes (w, part);
    }

    bool readPart (ByteReader& r, Part& part)
    {
        std::uint32_t tag = 0;
        ByteReader body;

        while (r.nextChunk (tag, body))
        {
            if (tag == kSideScenes && ! readSideScenes (body, part))
                return false;

            if (tag == kSceneLock && ! readSceneLock (body, part))
                return false;

            if (tag != kTrackSound)
                continue;

            std::uint8_t index = 0;
            if (! body.u8 (index)) return false;

            TrackSound ignored;
            auto& sound = isValidTrack (index) ? part.track (index) : ignored;

            if (! readTrackSound (body, sound)) return false;
        }

        return ! r.failed();
    }
}
