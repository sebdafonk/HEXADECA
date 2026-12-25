#include "ProjectFormat.h"

#include <decatrack/core/model/Project.h>

#include <algorithm>

// Lecture d'un pattern du format projet (voir ProjectFormat.h). Séparé de ProjectReader.cpp.
namespace decatrack::model
{
    namespace
    {
        using serial::ByteReader;

        // Chaque fonction lit le contenu d'un chunk. Renvoie false si les données sont corrompues
        // (chunk tronqué, champ connu trop court). Les chunks inconnus sont sautés sans erreur.

        bool readStep (ByteReader& r, Step& step)
        {
            std::uint32_t tag = 0;
            ByteReader body;

            while (r.nextChunk (tag, body))
            {
                if (tag == format::kTrig)
                {
                    std::uint8_t v = 0;
                    if (! body.u8 (v)) return false;
                    if (v < kNumTrigTypes) step.trig = static_cast<TrigType> (v);
                }
                else if (tag == format::kLock)
                {
                    std::uint16_t id = 0;
                    float value = 0.0f;
                    if (! body.u16 (id) || ! body.f32 (value)) return false;
                    if (isValidParam (id)) step.setLock (static_cast<ParamId> (id), value);
                }
                else if (tag == format::kCondition)
                {
                    std::uint8_t type = 0, a = 0, b = 0;
                    if (! body.u8 (type) || ! body.u8 (a) || ! body.u8 (b)) return false;
                    step.condition = makeCondition (type, a, b); // inconnue ou invalide : aucune
                }
                else if (tag == format::kRecordTrig)
                {
                    step.record = true;
                }
                else if (tag == format::kSlideTrig)
                {
                    step.slide = true;
                }
                else if (tag == format::kOneShot)
                {
                    std::uint8_t v = 0;
                    if (! body.u8 (v)) return false;
                    step.oneShot = (v & 1u) != 0;
                    step.recordOneShot = (v & 2u) != 0;
                }
                else if (tag == format::kMicroTiming)
                {
                    std::int32_t v = 0;
                    if (! body.i32 (v)) return false;
                    step.setMicroTiming (v);
                }
            }

            return ! r.failed();
        }

        bool readPatternTrack (ByteReader& r, TrackPattern& track)
        {
            std::uint32_t tag = 0;
            ByteReader body;

            while (r.nextChunk (tag, body))
            {
                if (tag == format::kTrackLength)
                {
                    std::uint8_t v = 0;
                    if (! body.u8 (v)) return false;
                    track.length = std::min<int> (v, kMaxSteps);
                    continue;
                }

                if (tag == format::kTrackScale)
                {
                    std::uint8_t v = 0;
                    if (! body.u8 (v)) return false;
                    track.scale = v < kNumPatternScales ? static_cast<int> (v) : kFollowPatternScale;
                    continue;
                }

                if (tag == format::kTrackSwing)
                {
                    std::uint8_t v = 0;
                    if (! body.u8 (v)) return false;
                    track.swing = v < kMinSwing ? kFollowPatternSwing : std::min<int> (v, kMaxSwing);
                    continue;
                }

                if (tag != format::kStep)
                    continue;

                std::uint8_t index = 0;
                if (! body.u8 (index)) return false;

                Step ignored;
                auto& step = isValidStep (index) ? track.steps[index] : ignored;

                if (! readStep (body, step)) return false;
            }

            return ! r.failed();
        }
    }

    bool format::readPattern (ByteReader& r, Pattern& pattern)
    {
        std::uint32_t tag = 0;
        ByteReader body;

        while (r.nextChunk (tag, body))
        {
            if (tag == format::kPatternLength)
            {
                std::uint8_t v = 0;
                if (! body.u8 (v)) return false;
                pattern.setLength (v);
            }
            else if (tag == format::kPatternPart)
            {
                std::uint8_t v = 0;
                if (! body.u8 (v)) return false;
                pattern.setPartIndex (v);
            }
            else if (tag == format::kPatternScale)
            {
                std::uint8_t v = 0;
                if (! body.u8 (v)) return false;
                pattern.setScale (static_cast<PatternScale> (v));
            }
            else if (tag == format::kPatternInfinite)
            {
                std::uint8_t v = 0;
                if (! body.u8 (v)) return false;
                pattern.setInfinite (v != 0);
            }
            else if (tag == format::kPatternChainAfter)
            {
                std::uint16_t v = 0;
                if (! body.u16 (v)) return false;
                pattern.setChainAfter (v);
            }
            else if (tag == format::kPatternTempo)
            {
                double v = 0.0;
                if (! body.f64 (v)) return false;
                pattern.setTempo (v);
            }
            else if (tag == format::kPatternSwing)
            {
                std::uint8_t v = 0;
                if (! body.u8 (v)) return false;
                pattern.setSwing (v);
            }
            else if (tag == format::kPatternTrack)
            {
                std::uint8_t index = 0;
                if (! body.u8 (index)) return false;

                TrackPattern ignored;
                auto& track = isValidTrack (index) ? pattern.tracks[index] : ignored;

                if (! readPatternTrack (body, track)) return false;
            }
        }

        return ! r.failed();
    }
}
