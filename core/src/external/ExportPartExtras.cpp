#include "ExportContext.h"
#include "ExportValues.h"

#include <algorithm>

// Parts : réglages des enregistreurs et scènes (le reste : ExportParts.cpp).
namespace decatrack::external
{
    namespace
    {
        bool records (const model::Bank& bank, int partIndex, int t)
        {
            for (const auto& pattern : bank.patterns)
                if (pattern->partIndex == partIndex)
                    for (const auto& step : pattern->tracks[static_cast<std::size_t> (t)].steps)
                        if (step.record)
                            return true;

            return false;
        }
    }

    void writeScenes (const model::Project& project, const model::Part& part, const TrackPlan* plans,
                      std::uint8_t* out, SetExportReport& report)
    {
        for (std::size_t side = 0; side < model::kNumSceneSides; ++side)
            out[kSideScenes + side] = static_cast<std::uint8_t> (part.sideScene[side]);

        for (int s = 0; s < model::kNumScenes; ++s)
        {
            const auto& scene = part.scene (s);

            if (scene.empty())
                continue;

            ++report.scenes;

            for (int t = 0; t < kNumTracks; ++t)
            {
                if (! scene.usesTrack (t))
                    continue;

                if (t >= kSetTracks)
                {
                    report.leave ("scene locks on MIDI tracks");
                    continue;
                }

                model::Step locks;

                for (const auto& lock : scene.locks)
                    if (lock.track == t)
                        locks.setLock (lock.param, lock.value);

                LockBlock block;
                block.fill (kNoLock);
                const int left = encodeTrack (plans[t], project, part.track (t), &locks, block, report);
                report.leave ("scene locks (settings the machine cannot lock)", left);
                std::copy (block.begin(), block.end(),
                           out + kPartScenes + static_cast<std::size_t> (s * kSetTracks + t) * kLockBytes);
            }
        }
    }

    void writeRecorder (const model::Bank& bank, int partIndex, int t, const model::TrackSound& sound,
                        std::uint8_t* out, SetExportReport& report)
    {
        constexpr ParamId kRecorder[] = { ParamId::RecSource, ParamId::RecLength, ParamId::RecQuant, ParamId::RecTrig,
                                          ParamId::RecLoop, ParamId::RecFadeIn, ParamId::RecFadeOut, ParamId::RecSource2,
                                          ParamId::LoopPlayQuant };
        const bool pickup = sound.machine == model::MachineType::Pickup;
        bool changed = false;

        for (const auto id : kRecorder)
            changed = changed || sound.param (id) != model::paramInfo (id).defaultValue;

        if (! records (bank, partIndex, t) && ! pickup && ! changed)
            return;

        auto* r = out + kRecorderSetups + static_cast<std::size_t> (t) * kRecorderStride;
        const auto value = [&] (ParamId id) { return static_cast<int> (sound.param (id) + 0.5f); };
        const auto quantize = [&] (ParamId id) -> std::uint8_t // OFF, PLEN, puis 1, 4, 16 pas
        {
            constexpr std::uint8_t kBytes[] = { 0xff, 1, 4, 16, 0 };
            return kBytes[std::clamp (value (id), 0, 4)];
        };

        const auto input = inputChoice (sound.param (ParamId::RecSource));
        r[0] = input.pair == 0 ? input.value : 0; // INAB
        r[1] = input.pair == 1 ? input.value : 0; // INCD
        const int length = value (ParamId::RecLength);
        r[2] = static_cast<std::uint8_t> (length == 0 ? 64 : length - 1);
        r[3] = static_cast<std::uint8_t> (value (ParamId::RecTrig));

        // SRC3 : 0 « - », 1..8 = T1..T8, 9 MAIN.
        const int source = value (ParamId::RecSource2);
        r[4] = static_cast<std::uint8_t> (source == 1 ? 9 : (source >= 2 && source <= 1 + kSetTracks ? source - 1 : 0));
        report.leave ("recorder source on a MIDI track", source > 1 + kSetTracks ? 1 : 0);

        r[5] = value (ParamId::RecLoop) != 0 ? 1 : 0;
        r[6] = static_cast<std::uint8_t> (value (ParamId::RecFadeIn));
        r[7] = static_cast<std::uint8_t> (value (ParamId::RecFadeOut));
        r[9] = quantize (ParamId::RecQuant);
        r[10] = quantize (ParamId::LoopPlayQuant);

        if (pickup)
            r[8] = unitByte (sound.param (ParamId::LoopMonitorLevel));
    }
}
