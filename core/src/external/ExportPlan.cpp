#include "ExportUsage.h"
#include "ExportValues.h"
#include "ImportFxKnobs.h"
#include "ImportTone.h"

#include <decatrack/core/fx/FxKnobs.h>
#include <decatrack/core/seq/TrigParams.h>

#include <algorithm>
#include <cmath>

// Ce que devient une piste audio d'une part : mode de lecture, place du filtre, de l'EQ et des effets
// dans les deux effets de la machine, destinations des LFO.
namespace decatrack::external
{
    namespace
    {
        using model::ParamId;

        void planPlayback (const model::Project& project, const Usage& usage, TrackPlan& plan)
        {
            const auto& sound = usage.part.track (usage.track);

            if (! model::usesSampleFile (sound.machine))
                return;

            const auto setupOf = [&] (int slot) -> const model::SampleSetup& { return project.sampleSetup (sound.machine, slot); };
            bool sliced = setupOf (sound.sampleSlot).hasSlices();
            usage.forEachStep ([&] (const model::Step& step) { sliced = sliced || setupOf (seq::sampleSlot (step, sound)).hasSlices(); });

            plan.slice = sliced && usage.any (ParamId::Slice, [] (float v) { return v >= 0.5f; });
            plan.linearLength = ! plan.slice && usage.any (ParamId::Length, [] (float v) { return v < 1.0f; });

            if (! plan.slice)
                return;

            // LOOP AUTO de la machine : boucle les seules slices qui ont un point de boucle. Une piste qui ne
            // boucle jamais reste sur OFF.
            bool automatic = true, asked = false;
            const auto check = [&] (const model::Step& step)
            {
                const float loop = seq::lockedOrBase (step, sound, ParamId::Loop);
                const auto& setup = setupOf (seq::sampleSlot (step, sound));
                const int index = model::sliceIndex (setup, seq::lockedOrBase (step, sound, ParamId::Slice));
                const bool loops = index >= 0 ? index < static_cast<int> (setup.points.size())
                                                    && setup.points[static_cast<std::size_t> (index)].loop >= 0.0f
                                              : setup.loopMode != model::LoopMode::Off;
                asked = asked || loop == 2.0f;
                automatic = automatic && (loop == 2.0f || (loop == 0.0f && ! loops));
            };
            usage.forEachStep (check);
            check (model::Step {});
            plan.autoLoop = automatic && asked;
        }

        std::uint8_t codeOf (fx::FxType type, bool preDelay) noexcept
        {
            switch (type)
            {
                case fx::FxType::Delay:   return kDelayType;
                case fx::FxType::Reverb:  return preDelay ? kDarkType : kPlateType; // PRE : la reverb sombre seule
                case fx::FxType::Chorus:  return kChorusType;
                case fx::FxType::Phaser:  return kPhaserType;
                case fx::FxType::Flanger: return kFlangerType;
                case fx::FxType::Comp:    return kCompType;
                case fx::FxType::Lofi:    return kLofiType;
                case fx::FxType::Spatial: return kSpatialType;
                case fx::FxType::DjEq:    return kDjEqType;
                case fx::FxType::Comb:    return kCombType;
                case fx::FxType::Off:     break;
            }

            return kNoFxType;
        }

        bool effectTwoOnly (std::uint8_t code) noexcept { return code == kDelayType || isReverbType (code); }

        const char* nameOf (FxSource source) noexcept
        {
            switch (source)
            {
                case FxSource::Filter: return "filter";
                case FxSource::Eq:     return "EQ";
                case FxSource::Fx1:    return "FX1 effect";
                case FxSource::Fx2:    return "FX2 effect";
                case FxSource::Filler: break;
            }

            return "effect";
        }

        // Filtre, EQ, FX1 et FX2, dans l'ordre du traitement, sur les deux effets de la machine. DLY et
        // REV n'existent que sur le second.
        void planEffects (const Usage& usage, TrackPlan& plan, SetExportReport& report)
        {
            std::vector<FxPlace> items;
            const bool filter = usage.any (ParamId::FilterType, [] (float v) { return v >= 0.5f; })
                                || usage.any (ParamId::FilterHighCut, [] (float v) { return v < 19999.0f; });

            if (filter)
                items.push_back ({ kFilterType, FxSource::Filter });

            // L'EQ de la machine n'a que deux bandes : les deux plus fortes.
            constexpr ParamId kGains[3] = { ParamId::EqLowGain, ParamId::EqMidGain, ParamId::EqHighGain };
            std::array<float, 3> strength {};
            int bands = 0;

            for (int i = 0; i < 3; ++i)
            {
                float best = 0.0f;
                usage.any (kGains[i], [&best] (float v) { best = std::max (best, std::abs (v)); return false; });

                // Un LFO sur le gain d'une bande à plat s'entend aussi.
                for (int lfo = 0; lfo < model::kNumLfos; ++lfo)
                    if (static_cast<int> (usage.part.track (usage.track).param (model::lfoParam (lfo, model::LfoField::Dest)) + 0.5f)
                        == static_cast<int> (mod::LfoDest::EqLowGain) + i)
                        best = std::max (best, 18.0f * std::abs (usage.maximum (model::lfoParam (lfo, model::LfoField::Depth))));
                strength[static_cast<std::size_t> (i)] = best;
                bands += best > 0.0f ? 1 : 0;
            }

            if (bands > 0)
            {
                items.push_back ({ kEqType, FxSource::Eq });
                const int weakest = static_cast<int> (std::min_element (strength.begin(), strength.end()) - strength.begin());
                int used = 0;

                for (int i = 0; i < 3 && used < 2; ++i)
                    if (strength[static_cast<std::size_t> (i)] > 0.0f && (bands < 3 || i != weakest))
                        plan.eqBands[static_cast<std::size_t> (used++)] = i;

                report.leave ("third EQ band (the machine's EQ has two)", bands > 2 ? 1 : 0);
            }

            const bool preDelay[2] = { usage.maximum (model::fxKnobParam (0, 1)) > 0.0f,
                                       usage.maximum (model::fxKnobParam (1, 1)) > 0.0f };

            for (int s = 0; s < model::kNumFxSlots; ++s)
            {
                const auto type = fx::fxTypeFromValue (usage.part.track (usage.track).param (model::fxTypeParam (s)));

                if (type != fx::FxType::Off)
                    items.push_back ({ codeOf (type, preDelay[s]), s == 0 ? FxSource::Fx1 : FxSource::Fx2 });
            }

            const auto drop = [&] (std::size_t index, const char* why)
            {
                report.leave (std::string (nameOf (items[index].source)) + why);
                items.erase (items.begin() + static_cast<std::ptrdiff_t> (index));
            };

            // Un seul delay ou reverb : celui de FX2 (le dernier).
            for (std::size_t i = items.size(), kept = 0; i-- > 0;)
                if (effectTwoOnly (items[i].code) && kept++ > 0)
                    drop (i, ": the machine has one delay or reverb per track (effect 2)");

            for (const auto source : { FxSource::Eq, FxSource::Fx1, FxSource::Filter })
                for (std::size_t i = 0; items.size() > 2 && i < items.size(); ++i)
                    if (items[i].source == source && ! effectTwoOnly (items[i].code))
                        drop (i, ": the machine has two effects per track");

            if (items.size() == 2)
            {
                if (effectTwoOnly (items[0].code))
                {
                    std::swap (items[0], items[1]);
                    report.approximate ("effect order changed (delay and reverb are on effect 2)");
                }

                plan.fx = { items[0], items[1] };
            }
            else if (items.size() == 1)
                plan.fx[items[0].source == FxSource::Fx2 || effectTwoOnly (items[0].code) ? 1 : 0] = items[0];

            // Effet libre : celui d'une piste neuve, qui ne change pas le son (filtre ouvert, delay sans envoi).
            for (std::size_t s = 0; s < 2; ++s)
                if (plan.fx[s].source == FxSource::Filler)
                    plan.fx[s].code = s == 0 ? kFilterType : kDelayType;
        }

        // Dosage du delay : DIR assez bas pour le plus fort des MIX demandés (voir delayMixKnob).
        void planSends (const Usage& usage, TrackPlan& plan)
        {
            for (int s = 0; s < model::kNumFxSlots; ++s)
            {
                const int place = plan.slotOf (s == 0 ? FxSource::Fx1 : FxSource::Fx2);

                if (place < 0)
                    continue;

                const auto code = plan.fx[static_cast<std::size_t> (place)].code;
                const auto mix = model::fxKnobParam (s, 5);

                if (code == kDelayType)
                {
                    const float loudest = usage.maximum (mix);
                    plan.delayDir = loudest > 0.5f ? byteOf (254.0 * (1.0 - loudest)) : std::uint8_t { 127 };
                    // MIX et FB à 0 : le répéteur tel que l'import le reprend.
                    plan.repeater = loudest == 0.0f && usage.maximum (model::fxKnobParam (s, 1)) == 0.0f;
                }
                else if (isReverbType (code))
                    plan.reverbSend = usage.part.track (usage.track).param (mix) == 0.5f
                                      || usage.any (ParamId::ReverbSend, [] (float v) { return v < 1.0f; });
            }
        }

    }

    TrackPlan planTrack (const model::Project& project, int bank, int part, const model::Part& sound, int track,
                         SetExportReport& report)
    {
        const Usage usage { project.banks[static_cast<std::size_t> (bank)], part, sound, track };
        const auto& mix = project.trackMix (track);

        TrackPlan plan;
        plan.bpm = project.tempo;
        plan.balance = mix.balance;
        plan.overflowDb = std::max (0.0f, mix.levelDb - kMaxLevelDb);
        plan.fx = { FxPlace { kFilterType, FxSource::Filler }, FxPlace { kDelayType, FxSource::Filler } };
        plan.untouched = sound.track (track) == model::TrackSound {} && ! usage.isPlayed() && plan.balance == 0.0f
                         && plan.overflowDb == 0.0f;

        if (plan.untouched)
            return plan;

        plan.fx = {};
        planPlayback (project, usage, plan);
        planEffects (usage, plan, report);
        planSends (usage, plan);
        planLfos (usage, plan, report);
        return plan;
    }
}
