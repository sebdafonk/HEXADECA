#include "ImportContext.h"

#include <algorithm>
#include <cmath>

// Page AMP et niveaux de piste. La machine ne donne pas ses courbes : valeurs approchées, à
// contrôler à l'oreille. Le manuel donne seulement le HOLD en pas, 127 = infini.
namespace decatrack::external
{
    namespace
    {
        constexpr int kAmpUnity = 64;          // VOL : 0 dB
        constexpr float kMaxAmpDb = 12.0f;     // VOL à fond
        constexpr float kUnityLevel = 108.0f;  // LEVEL d'origine : 0 dB du mixeur
        constexpr float kMaxTimeMs = 10000.0f; // ATK et REL à fond

        float timeMs (std::uint8_t value) noexcept
        {
            const float position = static_cast<float> (value) / static_cast<float> (kInfinite);
            return position * position * kMaxTimeMs;
        }

        // Plus petite et plus grande valeur d'un VOL (dB) sur les pas et les scènes d'une piste jouée.
        float loudestVolume (const SetBank& bank, int part, int t)
        {
            const auto source = bank.part (part);
            float loudest = ampVolumeDb (source[kPartAmp + static_cast<std::size_t> (t) * kPartParamsStride + kAmpVolume]);
            const auto scan = [&loudest] (const std::uint8_t* locks)
            {
                if (const auto value = locks[kLockAmp + kAmpVolume]; value != kNoLock)
                    loudest = std::max (loudest, ampVolumeDb (value));
            };

            forEachLock (bank, part, t, scan);
            return loudest;
        }

        struct PartRef { const LoadedBank* bank = nullptr; int part = 0; };

        // La part dont le mixeur prend le niveau : celle du pattern choisi à l'ouverture si la piste
        // y joue, sinon la première où elle joue.
        PartRef referencePart (std::span<const LoadedBank> banks, int selectedBank, int selectedPattern, int t)
        {
            const auto plays = [t] (const LoadedBank& b, int part)
            { return (b.used[static_cast<std::size_t> (part)] >> t & 1u) != 0; };

            for (const auto& b : banks)
                if (b.index == selectedBank)
                    if (const int part = b.bank.settings (selectedPattern).part; plays (b, part))
                        return { &b, part };

            for (const auto& b : banks)
                for (int part = 0; part < kSetParts; ++part)
                    if (plays (b, part))
                        return { &b, part };

            return {};
        }
    }

    float ampVolumeDb (std::uint8_t value) noexcept
    {
        if (value == 0)
            return model::kMixLevelMinDb;

        if (value >= kAmpUnity)
            return static_cast<float> (value - kAmpUnity) * kMaxAmpDb / static_cast<float> (kInfinite - kAmpUnity);

        return 40.0f * std::log10 (static_cast<float> (value) / static_cast<float> (kAmpUnity));
    }

    float volumeParam (std::uint8_t value, float excessDb) noexcept
    {
        const float unity = model::paramInfo (model::ParamId::Volume).defaultValue;
        return model::clampParam (model::ParamId::Volume, unity * std::pow (10.0f, (ampVolumeDb (value) - excessDb) / 20.0f));
    }

    float attackMs (std::uint8_t value) noexcept { return timeMs (value); }

    float releaseMs (std::uint8_t value) noexcept
    {
        const float minimum = model::paramInfo (model::ParamId::Release).defaultValue;
        return value >= kInfinite ? minimum : std::max (minimum, timeMs (value));
    }

    float holdToGate (std::uint8_t hold) noexcept
    {
        return model::clampParam (model::ParamId::Gate, hold >= kInfinite ? model::paramInfo (model::ParamId::Gate).maxValue
                                                                          : static_cast<float> (hold));
    }

    void importAmp (model::TrackSound& sound, const std::uint8_t* amp, float excessDb)
    {
        using model::ParamId;
        sound.setParam (ParamId::Attack, attackMs (amp[kAmpAttack]));
        sound.setParam (ParamId::Release, releaseMs (amp[kAmpRelease]));
        // REL infini : le son ne s'arrête pas au bout du HOLD.
        sound.setParam (ParamId::Gate, holdToGate (amp[kAmpRelease] >= kInfinite ? kInfinite : amp[kAmpHold]));
        sound.setParam (ParamId::Volume, volumeParam (amp[kAmpVolume], excessDb));
        sound.setParam (ParamId::Pan, panFromByte (amp[kAmpBalance]));
    }

    // Niveaux de piste -> mixeur (un seul par projet). Le Volume d'une note ne monte que d'environ
    // 2 dB au-dessus de sa valeur d'origine : ce que les VOL demandent en plus passe aussi au mixeur.
    void importLevels (ImportContext& context, std::span<const LoadedBank> banks, int selectedBank, int selectedPattern)
    {
        const float headroom = -20.0f * std::log10 (model::paramInfo (model::ParamId::Volume).defaultValue);

        for (int t = 0; t < kSetTracks; ++t)
        {
            const auto reference = referencePart (banks, selectedBank, selectedPattern, t);

            if (reference.bank == nullptr)
                continue;

            const auto levelOf = [t] (const SetBank& bank, int part)
            { return bank.part (part)[kPartLevels + 2 * static_cast<std::size_t> (t)]; };

            const auto level = levelOf (reference.bank->bank, reference.part);
            float loudest = model::kMixLevelMinDb;
            bool differs = false;

            for (const auto& b : banks)
                for (int part = 0; part < kSetParts; ++part)
                    if ((b.used[static_cast<std::size_t> (part)] >> t & 1u) != 0)
                    {
                        loudest = std::max (loudest, loudestVolume (b.bank, part, t));
                        differs = differs || levelOf (b.bank, part) != level;
                    }

            float db = level == 0 ? model::kMixLevelMinDb : 40.0f * std::log10 (static_cast<float> (level) / kUnityLevel);
            const int destination = context.destinationTrack (t);

            if (context.masterTrack && t == kSetTracks - 1) // ne joue aucune note : tout au mixeur
            {
                const auto part = reference.bank->bank.part (reference.part);
                db += ampVolumeDb (part[kPartAmp + static_cast<std::size_t> (t) * kPartParamsStride + kAmpVolume]);
            }
            else
            {
                const float excess = std::clamp (loudest - headroom, 0.0f, std::max (0.0f, model::kMixLevelMaxDb - db));
                context.volumeExcess[static_cast<std::size_t> (t)] = excess;
                db += excess;
            }

            auto mix = context.project.trackMix (destination);
            mix.setLevelDb (db);
            context.project.setTrackMix (destination, mix);
            context.report.ignore ("track level differs between parts: the mixer keeps one value", differs ? 1 : 0);
        }
    }
}
