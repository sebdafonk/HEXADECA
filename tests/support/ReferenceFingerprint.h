#pragma once

#include <decatrack/core/Constants.h>
#include <decatrack/core/render/RenderCompare.h>

#include <algorithm>
#include <cstdint>

namespace decatrack::test
{
    // Les empreintes [reference] datent des 10 pistes : mix, T1..T10 et, selon le rendu, la Cue. À 16 pistes,
    // on les calcule toujours sur ces canaux-là, et les bus ajoutés (T11..T16) doivent rester muets
    // (sinon : 0, qui ne correspond à aucune empreinte).
    inline constexpr int kReferenceTracks = 10;

    inline std::uint64_t referenceFingerprint (const render::MultiChannelBuffer& out)
    {
        const bool hasCue = out.numChannels() == kNumOutputChannels;

        if (! hasCue && out.numChannels() != kNumTrackBusChannels)
            return render::fingerprint (out); // mix seul : disposition inchangée

        const int kept = (1 + kReferenceTracks) * kChannelsPerBus;
        const int cueLeft = kCueOutputBus * kChannelsPerBus;
        render::MultiChannelBuffer legacy (kept + (hasCue ? kChannelsPerBus : 0), out.numFrames());

        for (int c = 0; c < out.numChannels(); ++c)
        {
            const bool cue = hasCue && c >= cueLeft;

            if (c < kept || cue)
                std::copy_n (out.channel (c), out.numFrames(), legacy.channel (cue ? kept + c - cueLeft : c));
            else
                for (std::int64_t i = 0; i < out.numFrames(); ++i)
                    if (out.sample (c, i) != 0.0f)
                        return 0;
        }

        return render::fingerprint (legacy);
    }
}
