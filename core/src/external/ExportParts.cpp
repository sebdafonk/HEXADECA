#include "ExportContext.h"
#include "ExportValues.h"
#include "ImportTone.h"

#include <decatrack/core/fx/FxKnobs.h>

#include <algorithm>

// Parts : machines, slots, réglages des pistes audio et MIDI, scènes.
namespace decatrack::external
{
    namespace
    {
        using model::MachineType;
        using model::ParamId;

        std::size_t machineIndex (MachineType machine) noexcept
        {
            switch (machine) // ordre des réglages de lecture : Static, Flex, Thru, Neighbor, Pickup
            {
                case MachineType::Static:   return 0;
                case MachineType::Thru:     return 2;
                case MachineType::Neighbor: return 3;
                case MachineType::Pickup:   return 4;
                default:                    return 1;
            }
        }

        std::uint8_t machineCode (MachineType machine) noexcept
        {
            constexpr std::uint8_t kCodes[] = { kStaticCode, kFlexCode, kThruCode, kNeighborCode, kPickupCode };
            return kCodes[machineIndex (machine)];
        }

        struct PartWriter
        {
            const model::Project& project;
            const model::Bank& bank;
            int partIndex;
            const model::Part& part;
            const SamplePool& pool;
            std::uint8_t* out;
            SetExportReport& report;

            // Vrai si la part, un pas à trig ou une scène donne à ce réglage une valeur qui agit.
            template <typename Test>
            bool uses (int t, ParamId id, Test&& test) const
            {
                if (test (part.track (t).param (id)))
                    return true;

                for (const auto& pattern : bank.patterns)
                    if (pattern->partIndex == partIndex)
                        for (const auto& step : pattern->tracks[static_cast<std::size_t> (t)].steps)
                            if (const auto* lock = step.findLock (id); lock != nullptr && step.hasTrig() && test (lock->value))
                                return true;

                for (const auto& scene : part.scenes)
                    if (const auto* lock = scene.find (t, id); lock != nullptr && test (lock->value))
                        return true;

                return false;
            }

            void writeSlot (int t, const model::TrackSound& sound)
            {
                if (! model::usesSampleFile (sound.machine))
                    return;

                const bool isStatic = sound.machine == MachineType::Static;
                int slot = sound.sampleSlot;

                if (! isStatic && isRecorderSlot (slot) && recorderOfSlot (slot) < kSetTracks)
                    slot = kSetSlots + recorderOfSlot (slot);
                else if (slot < 0 || slot >= kSetSlots)
                {
                    report.leave ("track reading a recorder the machine does not have", slot >= kSetSlots ? 1 : 0);
                    slot = pool.emptySlot (isStatic);
                }

                out[kSlots + static_cast<std::size_t> (t) * kSlotsStride + (isStatic ? 0 : 1)] = static_cast<std::uint8_t> (slot);
            }

            // Page SETUP de lecture : XLOOP, SLIC, LEN, RATE, TSTR.
            void writePlaybackSetup (int t, const model::TrackSound& sound, const TrackPlan& plan)
            {
                if (! model::usesSampleFile (sound.machine))
                    return;

                auto* setup = out + kPlaybackSetup + static_cast<std::size_t> (t) * kPlaybackStride + machineIndex (sound.machine) * 6;
                const int loop = static_cast<int> (sound.param (ParamId::Loop) + 0.5f);
                const int stretch = std::clamp (static_cast<int> (sound.param (ParamId::Stretch) + 0.5f), 0, 3);
                constexpr std::uint8_t kStretch[] = { 0, 2, 3, 1 }; // OFF, NORMAL, BEAT, AUTO

                setup[0] = static_cast<std::uint8_t> (plan.autoLoop || loop == 2 ? 1 : (loop == 1 ? 2 : 0));
                setup[1] = plan.slice ? 1 : 0;
                setup[2] = plan.linearLength ? 1 : 0;
                setup[3] = sound.param (ParamId::RateMode) >= 0.5f ? 1 : 0;
                setup[4] = kStretch[stretch];
            }

            void writeEffectSetup (int t, const model::TrackSound& sound, const TrackPlan& plan)
            {
                auto* pages = out + kTrackSetups + static_cast<std::size_t> (t) * kTrackSetupsStride;

                for (std::size_t s = 0; s < 2; ++s)
                {
                    const auto place = plan.fx[s];
                    auto* setup = pages + kSetupFx + 6 * s;
                    const auto defaults = fxDefaults (place.code).setup;
                    std::copy (defaults.begin(), defaults.end(), setup);
                    const int fx = place.source == FxSource::Fx1 ? 0 : 1;
                    const auto knob = [&] (int k) { return sound.param (model::fxKnobParam (fx, k)); };
                    const bool effect = place.source == FxSource::Fx1 || place.source == FxSource::Fx2;

                    if (place.source == FxSource::Eq)
                    {
                        for (std::size_t i = 0; i < 2; ++i) // 0 plateau grave, 1 cloche, 2 plateau aigu
                            if (plan.eqBands[i] >= 0)
                                setup[3 * i] = static_cast<std::uint8_t> (plan.eqBands[i]);
                    }
                    else if (effect && place.code == kDelayType)
                    {
                        setup[kDelayPing] = knob (4) >= 0.5f ? 1 : 0;
                        setup[kDelayDir] = plan.delayDir;
                        setup[kDelaySync] = 1;
                        setup[kDelayLock] = plan.repeater ? 1 : 0;
                        report.approximate (plan.repeater ? "delay used as repeater: freeze it by bringing SEND to 0"
                                                          : "delay: time, filters and level, check by ear");
                        report.approximate ("free delay time written as a note value at the project tempo",
                                            fx::knobs::delaySync (knob (3)) ? 0 : 1);
                    }
                    else if (effect && isReverbType (place.code))
                    {
                        if (place.code == kDarkType)
                            setup[0] = unitByte (knob (1)); // PRE
                        setup[2] = unitByte (1.0f - knob (4)); // MONO
                        setup[5] = plan.reverbSend ? 1 : 0;    // MIXF
                        report.approximate ("reverb: one reverb type, time and tone, check by ear");
                    }
                }
            }

            void writeLfoSetup (int t, const model::TrackSound& sound, const TrackPlan& plan)
            {
                using model::LfoField;
                auto* pages = out + kTrackSetups + static_cast<std::size_t> (t) * kTrackSetupsStride;
                bool drawn = false;

                for (int lfo = 0; lfo < model::kNumLfos; ++lfo)
                {
                    const int target = plan.lfoTarget[static_cast<std::size_t> (lfo)];

                    if (target < 0)
                        continue;

                    const auto value = [&] (LfoField f) { return static_cast<int> (sound.param (model::lfoParam (lfo, f)) + 0.5f); };
                    // Ordre de l'import : TRI, SINE, SQR, SAW, EXP, RAMP ; 10 : hasard ; 11.. : dessinées des pistes.
                    const auto wave = static_cast<mod::LfoWave> (value (LfoField::Wave));
                    const int code = wave == mod::LfoWave::Random ? 10 : (wave == mod::LfoWave::Design ? 11 + t : value (LfoField::Wave));
                    drawn = drawn || wave == mod::LfoWave::Design;

                    pages[kSetupLfoDest + static_cast<std::size_t> (lfo)] = static_cast<std::uint8_t> (target);
                    pages[kSetupLfoWave + static_cast<std::size_t> (lfo)] = static_cast<std::uint8_t> (code);
                    pages[kSetupLfoMult + static_cast<std::size_t> (lfo)] = static_cast<std::uint8_t> (value (LfoField::Mult));
                    pages[kSetupLfoTrig + static_cast<std::size_t> (lfo)] = static_cast<std::uint8_t> (value (LfoField::Trig));
                    report.leave ("LFO start phase", sound.param (model::lfoParam (lfo, LfoField::Phase)) != 0.0f ? 1 : 0);
                }

                if (drawn) // forme dessinée : 16 octets signés (codage supposé)
                {
                    for (int i = 0; i < model::kLfoDesignSteps; ++i)
                        out[kLfoDesigns + static_cast<std::size_t> (t * model::kLfoDesignSteps + i)]
                            = static_cast<std::uint8_t> (static_cast<std::int8_t> (std::lround (sound.param (model::lfoDesignParam (i)) * 127.0f)));

                    report.approximate ("drawn LFO waveform: check on the machine");
                }
            }

            void writeAudioTrack (int t, const TrackPlan& plan)
            {
                const auto& sound = part.track (t);
                const auto& mix = project.trackMix (t);
                out[kPartLevels + 2 * static_cast<std::size_t> (t)] = levelByte (std::min (mix.levelDb, kMaxLevelDb));

                if (plan.untouched)
                    return;

                out[kMachines + static_cast<std::size_t> (t)] = machineCode (sound.machine);
                out[kFx1Types + static_cast<std::size_t> (t)] = plan.fx[0].code;
                out[kFx2Types + static_cast<std::size_t> (t)] = plan.fx[1].code;
                writeSlot (t, sound);

                auto* playback = out + kPlayback + static_cast<std::size_t> (t) * kPlaybackStride + machineIndex (sound.machine) * 6;
                auto* params = out + kPartParams + static_cast<std::size_t> (t) * kPartParamsStride;

                LockBlock block {};
                std::copy_n (playback, 6, block.begin());
                std::copy_n (params, 12, block.begin() + 6); // LFO et AMP d'origine

                for (std::size_t s = 0; s < 2; ++s)
                {
                    const auto defaults = fxDefaults (plan.fx[s].code).main;
                    std::copy (defaults.begin(), defaults.end(), block.begin() + static_cast<std::ptrdiff_t> (kLockFx + 6 * s));
                }

                if (project.isMaster (t)) // la piste master ne joue rien : ses réglages de lecture ne comptent pas
                {
                    auto master = sound;
                    master.setParam (ParamId::Volume, model::paramInfo (ParamId::Volume).defaultValue);
                    encodeTrack (plan, project, master, nullptr, block, report);
                }
                else
                    encodeTrack (plan, project, sound, nullptr, block, report);

                std::copy_n (block.begin(), 6, playback);
                std::copy_n (block.begin() + 6, kPartParamsStride, params);
                writePlaybackSetup (t, sound, plan);
                writeEffectSetup (t, sound, plan);
                writeLfoSetup (t, sound, plan);
                writeRecorder (bank, partIndex, t, sound, out, report);

                report.leave ("envelope decay and sustain (not on the machine)",
                              uses (t, ParamId::Sustain, [] (float v) { return v < 1.0f; }) ? 1 : 0);
                report.leave ("FREEZE of a delay (only a repeater can freeze)",
                              ! plan.repeater && uses (t, ParamId::Freeze, [] (float v) { return v >= 0.5f; }) ? 1 : 0);
            }

        };
    }

    void writeParts (const model::Project& project, int b, const SamplePool& pool, std::uint8_t* bankData,
                     std::size_t partsOffset, std::vector<TrackPlan>& plans, SetExportReport& report)
    {
        const auto& bank = project.banks[static_cast<std::size_t> (b)];
        const bool os140 = bankData[kHeaderBytes - 1] >= 23;
        auto* flags = bankData + partsOffset + kPartCount * kSetPartBytes;
        plans.clear();

        const auto write = [&] (int p, const model::Part& part, std::uint8_t* out, std::vector<TrackPlan>& target,
                                SetExportReport& into)
        {
            const std::size_t first = target.size();

            for (int t = 0; t < kSetTracks; ++t)
                target.push_back (planTrack (project, b, p, part, t, into));

            PartWriter writer { project, bank, p, part, pool, out, into };

            for (int t = 0; t < kSetTracks; ++t)
            {
                writer.writeAudioTrack (t, target[first + static_cast<std::size_t> (t)]);
                writeMidiPart (project, part, t, os140, out, into);
            }

            writeScenes (project, part, target.data() + first, out, into);
        };

        for (int p = 0; p < kSetParts; ++p)
        {
            auto* current = bankData + partsOffset + static_cast<std::size_t> (p) * kSetPartBytes;
            auto* saved = current + static_cast<std::size_t> (kSetParts) * kSetPartBytes;
            const auto& savedPart = bank.savedParts[static_cast<std::size_t> (p)];
            write (p, *bank.parts[static_cast<std::size_t> (p)], current, plans, report);

            if (savedPart) // la copie de SAVE Part ; son rapport ferait double emploi
            {
                std::vector<TrackPlan> ignoredPlans;
                SetExportReport ignored;
                write (p, **savedPart, saved, ignoredPlans, ignored);
                flags[p] = 1;
            }
            else
                std::copy_n (current, kSetPartBytes, saved);
        }
    }
}
