#include "ExportValues.h"
#include "ExportWriter.h"

#include <decatrack/core/mod/Lfo.h>

#include <algorithm>
#include <cmath>

// Page AMP et LFO des 32 octets (ExportLocks.cpp).
namespace decatrack::external
{
    namespace
    {
        // HOLD en pas (127 : sans fin) et REL (127 : jusqu'au bout du sample).
        std::array<std::uint8_t, 2> holdRelease (float gate, float release) noexcept
        {
            if (gate >= model::paramInfo (ParamId::Gate).maxValue)
                return { kInfinite, release <= model::paramInfo (ParamId::Release).defaultValue + 0.5f
                                        ? kInfinite : byteOf (timeByte (release), 0, 126) };

            return { byteOf (gate, 1, 126), byteOf (timeByte (release), 0, 126) };
        }
    }

    void writeAmp (Writer& w, SetExportReport& report)
    {
        if (w.take (ParamId::Attack))
            w.put (kLockAmp + kAmpAttack, timeByte (w.value (ParamId::Attack)));

        const bool gate = w.take (ParamId::Gate), release = w.take (ParamId::Release);

        if (gate || release)
        {
            const auto bytes = holdRelease (w.value (ParamId::Gate), w.value (ParamId::Release));
            const auto base = holdRelease (w.sound.param (ParamId::Gate), w.sound.param (ParamId::Release));

            if (w.step == nullptr || gate || bytes[0] != base[0])
                w.put (kLockAmp + kAmpHold, bytes[0]);
            if (w.step == nullptr || release || bytes[1] != base[1])
                w.put (kLockAmp + kAmpRelease, bytes[1]);
        }

        if (w.take (ParamId::Volume))
        {
            const float volume = w.value (ParamId::Volume);
            const float db = volume <= 0.0f ? model::kMixLevelMinDb
                                           : static_cast<float> (20.0 * std::log10 (volume / model::paramInfo (ParamId::Volume).defaultValue))
                                                 + w.plan.overflowDb;
            report.approximate ("level above +12 dB, limited", db > 12.05f ? 1 : 0);
            w.put (kLockAmp + kAmpVolume, volume <= 0.0f ? std::uint8_t { 0 } : ampVolumeByte (db));
        }

        if (w.take (ParamId::Pan))
            w.put (kLockBalance, bipolarByte (std::clamp (w.value (ParamId::Pan) + w.plan.balance, -1.0f, 1.0f)));
    }

    void writeLfos (Writer& w, SetExportReport& report)
    {
        using model::LfoField;

        for (int lfo = 0; lfo < model::kNumLfos; ++lfo)
        {
            const int target = w.plan.lfoTarget[static_cast<std::size_t> (lfo)];
            const auto speedId = model::lfoParam (lfo, LfoField::Speed), depthId = model::lfoParam (lfo, LfoField::Depth);

            if (target < 0)
                continue;

            if (w.take (speedId))
            {
                const float speed = w.value (speedId);
                report.approximate ("LFO running backwards: written forwards", speed < 0.0f ? 1 : 0);
                w.put (kLockLfoSpeed + static_cast<std::size_t> (lfo), byteOf (std::abs (speed)));
            }

            if (w.take (depthId))
            {
                // Inverse des profondeurs de l'import (ImportLfo.cpp).
                const auto dest = static_cast<mod::LfoDest> (static_cast<int> (w.sound.param (model::lfoParam (lfo, LfoField::Dest)) + 0.5f));
                double perStep = 2.0 / 127.0;

                if (dest == mod::LfoDest::Pitch)
                    perStep = 1.0 / 120.0;
                else if (dest == mod::LfoDest::Pan || dest == mod::LfoDest::FilterFreq || dest == mod::LfoDest::FilterEnv)
                    perStep = 1.0 / 64.0;

                const float depth = w.value (depthId);
                report.approximate ("negative LFO depth: written positive", depth < 0.0f ? 1 : 0);
                w.put (kLockLfoDepth + static_cast<std::size_t> (lfo), byteOf (std::abs (depth) / perStep));
            }
        }
    }
}
