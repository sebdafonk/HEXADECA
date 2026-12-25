#include "ImportContext.h"

#include <decatrack/core/fx/FxKnobs.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <optional>

// Parts : machines, slots, transposition, effets et scènes.
namespace decatrack::external
{
    void setFx (model::TrackSound& sound, int slot, fx::FxType type)
    {
        sound.setParam (model::fxTypeParam (slot), static_cast<float> (type));
        const auto knobs = fx::fxDefaultKnobs (type);

        for (int k = 0; k < model::kFxKnobs; ++k)
            sound.setParam (model::fxKnobParam (slot, k), static_cast<float> (knobs[static_cast<std::size_t> (k)]));
    }

    namespace
    {
        // Positions dans un bloc Part.
        constexpr std::size_t kFx1Types = 9, kFx2Types = 17;    // un octet par piste
        constexpr std::size_t kSideScenes = 0x19;               // scène de A, puis de B
        constexpr std::size_t kMachines = 0x2b;                 // un octet par piste
        constexpr std::size_t kPlayback = 0x33;                 // 5 machines x 6 réglages par piste
        constexpr std::size_t kPlaybackStride = 30;
        constexpr std::size_t kPlaybackSetup = 0x1e3;          // XLOOP, SLIC, LEN, RATE, TSTR, TSNS : 5 machines
        constexpr std::size_t kSetupSlice = 1;
        constexpr std::size_t kSlots = 0x2d3;                   // Static, Flex, ?, ?, enregistreur
        constexpr std::size_t kSlotsStride = 5;
        constexpr std::size_t kTrackSetups = 0x2fb;            // pages SETUP : LFO, AMP, effet 1, effet 2, ? (6 chacun)
        constexpr std::size_t kTrackSetupsStride = 30;
        constexpr int kDelayLock = 4;                           // SETUP du delay : X, TAPE, DIR, SYNC, LOCK, PASS
        constexpr std::uint8_t kDelayType = 8;
        constexpr std::uint8_t kLofiType = 28;
        constexpr std::uint8_t kDefaultLevel = 108;

        constexpr std::uint8_t kAmpDefaults[6] = { 0, 127, 127, 64, 64, 127 };

        std::optional<model::MachineType> machineFromByte (std::uint8_t code) noexcept
        {
            switch (code)
            {
                case 0: return model::MachineType::Static;
                case 1: return model::MachineType::Flex;
                case 2: return model::MachineType::Thru;
                case 3: return model::MachineType::Neighbor;
                case 4: return model::MachineType::Pickup;
                default: return std::nullopt;
            }
        }

        bool differs (const std::uint8_t* values, const std::uint8_t (&defaults)[6]) noexcept
        {
            return std::memcmp (values, defaults, 6) != 0;
        }

        constexpr int kToneKnob = 2, kMixKnob = 5;

        // Lo-Fi (DIST, -, AMF, SRR, BRR, AMD) : filtre de sortie ouvert, tout le signal traité. Les
        // courbes de la machine ne sont pas connues : positions reprises telles quelles. L'oscillateur
        // d'amplitude (AMF, AMD) n'existe pas ici.
        void importLofi (ImportContext& context, model::TrackSound& sound, int slot,
                         const std::uint8_t* values, bool used)
        {
            setFx (sound, slot, fx::FxType::Lofi);

            for (const auto& k : kLofiKnobs)
                sound.setParam (model::fxKnobParam (slot, k.knob), lofiValue (values[k.source]));

            sound.setParam (model::fxKnobParam (slot, kToneKnob), 1.0f);
            sound.setParam (model::fxKnobParam (slot, kMixKnob), 1.0f);
            context.report.ignore ("lo-fi: levels are approximate, adjust by ear", used ? 1 : 0);
            context.report.ignore ("lo-fi amplitude modulator (AMF, AMD)", used && values[5] != 0 ? 1 : 0);
        }

        // values, setup : les réglages de l'effet (page principale et SETUP). used : la piste joue,
        // ses réglages perdus sont signalés.
        // dosed : un verrou de pas ou de scène monte le dernier réglage (SEND) au-dessus de 0.
        void importFx (ImportContext& context, model::TrackSound& sound, int slot, std::uint8_t code,
                       const std::uint8_t* values, const std::uint8_t* setup, bool used, bool dosed, DelayInfo& delay,
                       TrackTone& tone)
        {
            auto& report = context.report;

            switch (code)
            {
                case 0: break;
                case kFilterType:
                    if (tone.filter.slot == slot)
                        importFilter (report, sound, tone.filter, values, setup, used);
                    else // un seul filtre par piste
                        report.ignore ("second filter of a track", used ? 1 : 0);
                    break;
                case 5:
                case 13:
                case 16:
                case 17:
                case 18:
                case 19:
                case 24: importKnobEffect (context, sound, slot, code, values, used); break;
                case kDelayType: importDelay (context, sound, slot, values, setup, used, dosed, delay); break;
                case 12: importEq (context, sound, slot, values, setup, used); break;
                case kPlateType:
                case kSpringType:
                case kDarkType:
                    importReverb (report, sound, slot, code, values, setup, used, dosed, tone.reverb);
                    break;
                case kLofiType: importLofi (context, sound, slot, values, used); break;
                default: report.ignore ("unknown effect type", used ? 1 : 0); break;
            }
        }

        std::size_t playbackOffset (int t, model::MachineType machine) noexcept
        {
            // Static, Flex, Thru, Neighbor, Pickup : 6 réglages chacun.
            std::size_t machineIndex = 1;

            switch (machine)
            {
                case model::MachineType::Static:   machineIndex = 0; break;
                case model::MachineType::Thru:     machineIndex = 2; break;
                case model::MachineType::Neighbor: machineIndex = 3; break;
                case model::MachineType::Pickup:   machineIndex = 4; break;
                default: break;
            }

            return static_cast<std::size_t> (t) * kPlaybackStride + machineIndex * 6;
        }

        // Effets (bit = slot) dont un verrou d'un pas ou d'une scène de la part p monte le dernier réglage.
        unsigned dosedSlots (const SetBank& bank, int p, int t)
        {
            unsigned slots = 0;
            forEachLock (bank, p, t, [&slots] (const std::uint8_t* locks)
            {
                for (unsigned slot = 0; slot < 2; ++slot)
                    if (const auto value = locks[kLockFx + 6 * slot + 5]; value != kNoLock && value != 0)
                        slots |= 1u << slot;
            });

            return slots;
        }

        // Filtre de la piste : le premier effet qui en est un, et les bandes que la part, un pas ou une
        // scène utilisent.
        FilterInfo findFilter (const SetBank& bank, int p, int t)
        {
            const auto source = bank.part (p);
            const auto index = static_cast<std::size_t> (t);
            FilterInfo info;

            if (source[kFx1Types + index] == kFilterType)
                info.slot = 0;
            else if (source[kFx2Types + index] == kFilterType)
                info.slot = 1;
            else
                return info;

            const auto knob = 6 * static_cast<std::size_t> (info.slot);
            const auto* values = source.data() + kPartParams + index * kPartParamsStride + 12 + knob;
            info.base = values[0];
            info.width = values[1];

            const auto use = [&info] (int base, int width)
            {
                info.highPass = info.highPass || base > 0;
                info.lowPass = info.lowPass || base + width < 127;
            };

            use (info.base, info.width);
            forEachLock (bank, p, t, [&] (const std::uint8_t* locks)
            {
                const auto base = locks[kLockFx + knob], width = locks[kLockFx + knob + 1];
                use (base != kNoLock ? base : info.base, width != kNoLock ? width : info.width);
            });

            return info;
        }

        // LFO dont un pas ou une scène verrouille la profondeur au-dessus de 0 (bit = LFO).
        unsigned lockedLfos (const SetBank& bank, int p, int t)
        {
            unsigned lfos = 0;
            forEachLock (bank, p, t, [&lfos] (const std::uint8_t* locks)
            {
                for (int lfo = 0; lfo < model::kNumLfos; ++lfo)
                    if (const auto value = locks[9 + lfo]; value != kNoLock && value != 0)
                        lfos |= 1u << lfo;
            });

            return lfos;
        }

        void importTrack (ImportContext& context, const SetBank& bank, int p, int t,
                          model::TrackSound& sound, bool used, bool sliceMode, const PlaybackSetup& setup,
                          DelayInfo& delay, TrackTone& tone)
        {
            const auto source = bank.part (p);
            const unsigned dosed = dosedSlots (bank, p, t);
            auto& report = context.report;
            const auto index = static_cast<std::size_t> (t);
            const auto machine = machineFromByte (source[kMachines + index]);

            if (! machine)
            {
                report.ignore ("unknown machine", used ? 1 : 0);
                return;
            }

            sound = {};
            sound.machine = *machine;
            // Sur la machine, le son dure jusqu'au trig suivant (HOLD infini par défaut).
            sound.setParam (model::ParamId::Gate, model::paramInfo (model::ParamId::Gate).maxValue);

            const bool isMaster = context.masterTrack && t == kSetTracks - 1;

            if (playsSamples (*machine))
            {
                const bool isStatic = *machine == model::MachineType::Static;
                const int slot = source[kSlots + index * kSlotsStride + (isStatic ? 0 : 1)];

                if (slot < kSetSlots)
                    sound.sampleSlot = slot;
                else if (! isStatic && importedFlexSlot (slot) >= 0)
                    sound.sampleSlot = importedFlexSlot (slot);
                else
                    report.ignore ("track reading a recorder", used && ! isMaster ? 1 : 0);

                // Boucle et stretch : ceux de chaque sample (réglages du slot) si LOOP et TSTR sont sur AUTO,
                // sinon ceux de la piste. RATE : hauteur ou durée (RMOD).
                sound.setParam (model::ParamId::Loop, setup.loopFor (2.0f));
                sound.setParam (model::ParamId::Stretch, setup.stretch);
                sound.setParam (model::ParamId::RateMode, setup.rateTime ? 1.0f : 0.0f);
                report.ignore ("track loop mode PINGPONG (played as a forward loop)", used && ! isMaster && setup.pingPong ? 1 : 0);

                // Réglages de lecture de la machine choisie : PTCH, STRT, LEN, RATE, RTRG, RTIM.
                const auto* playback = source.data() + kPlayback + playbackOffset (t, *machine);
                sound.setParam (model::ParamId::Pitch, pitchFromByte (playback[0]));
                sound.setParam (model::ParamId::Rate, rateFromByte (playback[3]));
                sound.setParam (model::ParamId::RetrigCount, retrigCountFromByte (playback[4]));
                sound.setParam (model::ParamId::RetrigTime, retrigStepsFromByte (playback[5]));
                report.ignore ("retrig timing is approximate", used && ! isMaster && playback[4] != 0 ? 1 : 0);

                const int slices = slicesIn (context.project, sliceMode, sound, sound.sampleSlot);

                if (slices > 0)
                {
                    const float slice = sliceFromByte (playback[1], slices);
                    sound.setParam (model::ParamId::Slice, slice);
                    sound.setParam (model::ParamId::Loop,
                                    setup.loopFor (loopForSlice (context.project, sound, sound.sampleSlot, slice)));

                    if (setup.lengthInSlices())
                        sound.setParam (model::ParamId::SliceCount, sliceCountFromByte (playback[2]));
                }

                // Hors mode SLICE : STRT est le début, LEN (réglé sur TIME) la longueur, dans le sample.
                if (setup.linearStart())
                    sound.setParam (model::ParamId::Start, startFromByte (playback[1]));

                if (setup.linearLength())
                    sound.setParam (model::ParamId::Length, lengthFromByte (playback[2]));

                // La piste master ne lit aucun sample : ses réglages de lecture ne sont pas signalés.
                // Reste en mode SLICE : un STRT sans slice, ou LEN (plusieurs slices, longueur de slice).
                if (used && ! isMaster && setup.slice && ((playback[1] != 0 && slices == 0) || (setup.lenOn && playback[2] != 0)))
                    report.ignore ("playback settings (start, length) in slice mode");
            }

            if (*machine == model::MachineType::Thru || *machine == model::MachineType::Pickup)
            {
                const auto* main = source.data() + kPlayback + playbackOffset (t, *machine);

                if (*machine == model::MachineType::Thru)
                {
                    importThru (report, sound, main, used && ! isMaster);
                }
                else
                {
                    importPickup (report, sound, main, used && ! isMaster);
                    importRecorderSetup (report, sound, source, t, 0, used && ! isMaster, context.masterTrack);
                }
            }

            const auto* params = source.data() + kPartParams + index * kPartParamsStride;
            importAmp (sound, params + 6, context.volumeExcess[index]);

            if (used)
            {
                report.ignore ("AMP settings and track levels: approximate, check by ear",
                               differs (params + 6, kAmpDefaults) || source[kPartLevels + 2 * index] != kDefaultLevel ? 1 : 0);
            }

            const auto* setups = source.data() + kTrackSetups + index * kTrackSetupsStride;
            const std::array<std::uint8_t, 2> effects { source[kFx1Types + index], source[kFx2Types + index] };
            tone.filter = findFilter (bank, p, t);
            importFx (context, sound, 0, effects[0], params + 12, setups + 12, used, (dosed & 1u) != 0, delay, tone);
            importFx (context, sound, 1, effects[1], params + 18, setups + 18, used, (dosed & 2u) != 0, delay, tone);
            importLfos (report, sound, tone, params, setups, effects, sliceMode, lockedLfos (bank, p, t), used && ! isMaster);
        }

        // Octet SEND des verrous pour un delay en répéteur sur la piste t ; 0 : aucun.
        std::size_t freezeByte (std::span<const std::uint8_t> source, int t) noexcept
        {
            const auto index = static_cast<std::size_t> (t);
            const auto* setups = source.data() + kTrackSetups + index * kTrackSetupsStride;

            for (std::size_t slot = 0; slot < 2; ++slot)
                if (source[(slot == 0 ? kFx1Types : kFx2Types) + index] == kDelayType
                    && setups[12 + 6 * slot + kDelayLock] != 0)
                    return 18 + 6 * slot + 5;

            return 0;
        }

        void importScenes (ImportContext& context, std::span<const std::uint8_t> source, model::Part& part, int p)
        {
            for (int side = 0; side < model::kNumSceneSides; ++side)
            {
                const int scene = source[kSideScenes + static_cast<std::size_t> (side)];

                if (model::isValidScene (scene))
                    part.sideScene[static_cast<std::size_t> (side)] = scene;
            }

            for (int s = 0; s < kSetScenes; ++s)
                for (int t = 0; t < kSetTracks; ++t)
                {
                    const auto* locks = source.data() + kPartScenes
                                      + static_cast<std::size_t> (s * kSetTracks + t) * kLockBytes;

                    const auto& sound = part.track (context.destinationTrack (t));
                    const bool thru = sound.machine == model::MachineType::Thru;

                    if (locks[kLockPitch] != kNoLock && ! thru)
                        part.scene (s).set (context.destinationTrack (t), model::ParamId::Pitch,
                                            pitchFromByte (locks[kLockPitch]));

                    auto others = std::count_if (locks + 1, locks + kLockSample - 1,
                                                [] (std::uint8_t v) { return v != kNoLock; });

                    if (thru)
                    {
                        const auto setThru = [&] (model::ParamId id, float value)
                        { part.scene (s).set (context.destinationTrack (t), id, value); };
                        others -= importThruLocks (locks, setThru) - (locks[0] != kNoLock ? 1 : 0);
                    }

                    if (playsSamples (sound.machine) && locks[kLockRate] != kNoLock)
                    {
                        const float rate = rateFromByte (locks[kLockRate]);
                        part.scene (s).set (context.destinationTrack (t), model::ParamId::Rate, rate);
                        --others;
                    }

                    const auto set = [&] (model::ParamId id, float value)
                    { part.scene (s).set (context.destinationTrack (t), id, value); };

                    if (playsSamples (sound.machine))
                    {
                        others -= importRetrigLocks (locks, set);
                        others -= importRangeLocks (locks, context.playback[static_cast<std::size_t> (p)][static_cast<std::size_t> (t)], set);
                    }

                    others -= importLofiLocks (locks, context.lofiSlots[static_cast<std::size_t> (p)][static_cast<std::size_t> (t)], set);
                    others -= importKnobLocks (locks, context.fxCodes[static_cast<std::size_t> (p)][static_cast<std::size_t> (t)], set);
                    others -= importBalanceLock (locks, set);
                    const auto tone = toneLocks (locks, context.tones[static_cast<std::size_t> (p)][static_cast<std::size_t> (t)]);

                    for (int i = 0; i < tone.count; ++i)
                        set (tone.items[static_cast<std::size_t> (i)].first, tone.items[static_cast<std::size_t> (i)].second);

                    others -= tone.consumed;
                    others -= importAmpLocks (locks, context.volumeExcess[static_cast<std::size_t> (t)], set);

                    // XVOL (verrou de scène seulement, 6e octet de la page AMP : 0 MIN, 127 MAX, vu sur les presets d'usine) :
                    // MIN coupe la piste, MAX la laisse à son volume (celui de la scène, sinon de la part). DecaTrack
                    // mélange les volumes linéairement : le creux de mi-course que XVOL évitait revient.
                    if (const auto xvol = locks[kLockAmp + kAmpXvolume]; xvol != kNoLock)
                    {
                        const auto* base = part.scene (s).find (context.destinationTrack (t), model::ParamId::Volume);
                        const float volume = base != nullptr ? base->value : sound.param (model::ParamId::Volume);
                        set (model::ParamId::Volume, volume * static_cast<float> (std::min<int> (xvol, 127)) / 127.0f);
                        context.report.ignore ("scene volume fade (XVOL): linear fade instead of equal power");
                        --others;
                    }
                    others -= importDelayLocks (locks, context.delays[static_cast<std::size_t> (p)][static_cast<std::size_t> (t)], set);

                    const int slices = slicesIn (context.project,
                                                 context.sliceMode[static_cast<std::size_t> (p)][static_cast<std::size_t> (t)],
                                                 sound, sound.sampleSlot);

                    if (slices > 0 && locks[kLockStart] != kNoLock)
                    {
                        set (model::ParamId::Slice, sliceFromByte (locks[kLockStart], slices));
                        --others;
                    }

                    if (slices > 0 && locks[kLockStart + 1] != kNoLock
                        && context.playback[static_cast<std::size_t> (p)][static_cast<std::size_t> (t)].lengthInSlices())
                    {
                        set (model::ParamId::SliceCount, sliceCountFromByte (locks[kLockStart + 1]));
                        --others;
                    }
                    const auto send = context.freezeByte[static_cast<std::size_t> (p)][static_cast<std::size_t> (t)];

                    if (send != 0 && locks[send] == 0)
                    {
                        part.scene (s).set (context.destinationTrack (t), model::ParamId::Freeze, 1.0f);
                        --others;
                    }

                    context.report.ignore ("scene locks (other settings)", static_cast<int> (others));
                }
        }
    }

    std::uint8_t trackStart (std::span<const std::uint8_t> source, int t, model::MachineType machine) noexcept
    {
        return source[kPlayback + playbackOffset (t, machine) + 1];
    }

    void importParts (ImportContext& context, const SetBank& bank, int bankIndex, const UsedTracks& used)
    {
        for (int p = 0; p < kSetParts; ++p)
        {
            const auto source = bank.part (p);
            auto& part = context.project.editPart (bankIndex, p);

            for (int t = 0; t < kSetTracks; ++t)
            {
                const bool isStatic = machineFromByte (source[kMachines + static_cast<std::size_t> (t)]) == model::MachineType::Static;
                auto& delay = context.delays[static_cast<std::size_t> (p)][static_cast<std::size_t> (t)];
                delay = {};
                const bool sliceMode = source[kPlaybackSetup + static_cast<std::size_t> (t) * kPlaybackStride
                                              + (isStatic ? 0 : 6) + kSetupSlice] != 0;
                context.sliceMode[static_cast<std::size_t> (p)][static_cast<std::size_t> (t)] = sliceMode;

                const auto sourceMachine = machineFromByte (source[kMachines + static_cast<std::size_t> (t)]);
                auto& setup = context.playback[static_cast<std::size_t> (p)][static_cast<std::size_t> (t)];
                setup = sourceMachine && playsSamples (*sourceMachine)
                          ? readPlaybackSetup (source.data() + kPlaybackSetup + playbackOffset (t, *sourceMachine))
                          : PlaybackSetup {};

                auto& tone = context.tones[static_cast<std::size_t> (p)][static_cast<std::size_t> (t)];
                tone = {};
                importTrack (context, bank, p, t, part.track (context.destinationTrack (t)),
                             (used[static_cast<std::size_t> (p)] >> t & 1u) != 0, sliceMode, setup, delay, tone);
                context.freezeByte[static_cast<std::size_t> (p)][static_cast<std::size_t> (t)] = freezeByte (source, t);
                context.fxCodes[static_cast<std::size_t> (p)][static_cast<std::size_t> (t)]
                    = { source[kFx1Types + static_cast<std::size_t> (t)], source[kFx2Types + static_cast<std::size_t> (t)] };
                context.lofiSlots[static_cast<std::size_t> (p)][static_cast<std::size_t> (t)]
                    = (source[kFx1Types + static_cast<std::size_t> (t)] == kLofiType ? 1u : 0u)
                    | (source[kFx2Types + static_cast<std::size_t> (t)] == kLofiType ? 2u : 0u);
            }

            importScenes (context, source, part, p);
        }
    }
}
