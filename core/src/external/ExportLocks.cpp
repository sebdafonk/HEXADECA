#include "ExportValues.h"
#include "ExportWriter.h"

#include <decatrack/core/fx/FxKnobs.h>

#include <algorithm>

// Réglages d'une piste dans les 32 octets « lecture, LFO, AMP, effet 1, effet 2 » : ceux de la part
// (step == nullptr), les verrous d'un pas ou ceux d'une scène.
namespace decatrack::external
{
    namespace
    {
        using model::MachineType;
        using model::ParamId;

        void writePlayback (Writer& w)
        {
            const auto machine = w.sound.machine;

            if (machine == MachineType::Thru)
            {
                // INAB (octets 0, 1) et INCD (3, 4) : source et volume de chaque entrée.
                constexpr ParamId kSources[2][2] = { { ParamId::InSource, ParamId::InGain }, { ParamId::InSource2, ParamId::InGain2 } };
                bool taken[2] = { false, false };

                for (const auto& [sourceId, gainId] : kSources)
                {
                    const auto choice = inputChoice (w.value (sourceId));

                    if (choice.value == 0 || taken[choice.pair])
                    {
                        if (w.step == nullptr)
                            continue;
                        w.ignore (sourceId);
                        w.ignore (gainId);
                        continue;
                    }

                    taken[choice.pair] = true;
                    const std::size_t at = choice.pair == 0 ? 0 : 3;
                    const bool source = w.take (sourceId), gain = w.take (gainId);

                    if (source)
                        w.put (at, choice.value);
                    if (gain)
                        w.put (at + 1, inputByte (w.value (gainId)));
                }

                if (w.step == nullptr) // entrée absente : « - »
                    for (std::size_t pair = 0; pair < 2; ++pair)
                        if (! taken[pair])
                            w.put (pair * 3, 0);

                return;
            }

            if (machine == MachineType::Pickup)
            {
                constexpr std::uint8_t kDirections[] = { 2, 0, 1 }; // avant, arrière, aller-retour

                if (w.take (ParamId::Pitch))
                    w.put (kLockPitch, pitchByte (w.value (ParamId::Pitch)));
                if (w.take (ParamId::LoopDirection))
                    w.put (1, kDirections[std::clamp (static_cast<int> (w.value (ParamId::LoopDirection) + 0.5f), 0, 2)]);
                if (w.take (ParamId::LoopLength))
                    w.put (2, static_cast<std::uint8_t> (1 << std::clamp (static_cast<int> (w.value (ParamId::LoopLength) + 0.5f), 0, 6)));
                if (w.take (ParamId::LoopFeedback))
                {
                    const float feedback = w.value (ParamId::LoopFeedback);
                    w.put (4, feedback >= 1.0f ? std::uint8_t { 64 } : inputByte (unitFromGain (feedback)));
                }
                if (w.take (ParamId::LoopOp))
                    w.put (5, w.value (ParamId::LoopOp) >= 0.5f ? 0 : 1);
                return;
            }

            if (machine != MachineType::Flex && machine != MachineType::Static)
                return;

            if (w.take (ParamId::Pitch))
                w.put (kLockPitch, pitchByte (w.value (ParamId::Pitch)));

            if (w.plan.slice)
            {
                const int slot = w.step != nullptr ? seq::sampleSlot (*w.step, w.sound) : w.sound.sampleSlot;
                const int count = w.project.sampleSetup (machine, slot).slices;
                const bool locked = w.take (ParamId::Slice);

                if (locked || (w.step != nullptr && w.step->findLock (ParamId::SampleLock) != nullptr && count > 0))
                {
                    const int number = static_cast<int> (w.value (ParamId::Slice) + 0.5f);
                    w.put (kLockStart, static_cast<std::uint8_t> (number > 0 && count > 0 ? ((number - 1) % count) * 2 : 0));
                }

                if (w.take (ParamId::SliceCount))
                    w.put (kLockLength, byteOf ((w.value (ParamId::SliceCount) - 1.0f) * 2.0f));

                w.ignore (ParamId::Start);
                w.ignore (ParamId::Length);
            }
            else
            {
                if (w.take (ParamId::Start))
                    w.put (kLockStart, unitByte (w.value (ParamId::Start)));
                if (w.take (ParamId::Length) && w.plan.linearLength)
                    w.put (kLockLength, byteOf (w.value (ParamId::Length) * 127.0f, 1, 127));
                w.ignore (ParamId::Slice);
                w.ignore (ParamId::SliceCount);
            }

            if (w.take (ParamId::Rate))
                w.put (kLockRate, bipolarByte (w.value (ParamId::Rate)));
            if (w.take (ParamId::RetrigCount))
                w.put (kLockRetrig, byteOf (w.value (ParamId::RetrigCount), 0, 64));
            if (w.take (ParamId::RetrigTime))
                w.put (kLockRetrigTime, retrigTimeByte (w.value (ParamId::RetrigTime)));
        }

        // Réglages sans effet sur cette piste (effet ou machine absents) : ils ne sont pas perdus.
        void ignoreUnused (Writer& w)
        {
            w.ignore (ParamId::TrigCount); // écrit avec le trig
            w.ignore (ParamId::SampleLock);

            for (int fx = 0; fx < model::kNumFxSlots; ++fx)
                if (fx::fxTypeFromValue (w.sound.param (model::fxTypeParam (fx))) == fx::FxType::Off)
                    for (int k = 0; k < model::kFxKnobs; ++k)
                        w.ignore (model::fxKnobParam (fx, k));

            if (w.plan.slotOf (FxSource::Filter) < 0 && w.sound.param (ParamId::FilterType) < 0.5f)
                for (const auto id : { ParamId::FilterFreq, ParamId::FilterReso, ParamId::FilterEnvDepth,
                                       ParamId::FilterAttack, ParamId::FilterDecay })
                    w.ignore (id);

            // Boucle et stretch par pas : sans objet s'ils donnent ce que la piste fait déjà.
            if (w.step == nullptr)
                return;

            for (const auto id : { ParamId::Loop, ParamId::Stretch, ParamId::RateMode })
                if (w.value (id) == w.sound.param (id) || (id == ParamId::Loop && w.plan.autoLoop))
                    w.ignore (id);
        }

        void writeSampleLock (Writer& w)
        {
            if (w.step == nullptr)
                return;

            const auto* lock = w.step->findLock (ParamId::SampleLock);

            if (lock == nullptr)
                return;

            const int slot = static_cast<int> (lock->value + 0.5f) - 1;

            if (slot >= 0 && slot < kSetSlots)
                w.put (kLockSample, static_cast<std::uint8_t> (slot));
            else if (w.sound.machine == MachineType::Flex && isRecorderSlot (slot) && recorderOfSlot (slot) < kSetTracks)
                w.put (kLockSample, static_cast<std::uint8_t> (kSetSlots + recorderOfSlot (slot)));
        }
    }

    int encodeTrack (const TrackPlan& plan, const model::Project& project, const model::TrackSound& sound,
                     const model::Step* step, LockBlock& block, SetExportReport& report)
    {
        Writer w (plan, project, sound, step, block);
        writePlayback (w);
        writeAmp (w, report);
        writeLfos (w, report);
        writeEffects (w, report);
        writeSampleLock (w);
        ignoreUnused (w);
        return w.left();
    }
}
