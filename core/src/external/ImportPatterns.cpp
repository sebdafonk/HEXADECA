#include "ImportContext.h"

#include <algorithm>
#include <bit>

// Patterns : longueur, vitesse, part, trigs, verrous de sample et de hauteur.
namespace decatrack::external
{
    namespace
    {
        // Positions dans un bloc de piste.
        constexpr std::size_t kTrigs = 0x09;        // masque 64 bits
        constexpr std::size_t kOneShotMask = 0x21;  // one-shot de lecture (sens supposé : jamais vu)
        constexpr std::size_t kRecordMasks = 0x29;  // trigs d'enregistrement : REC1 (A/B), REC2 (C/D), REC3 (SRC3)
        constexpr std::size_t kOneShotRecordMask = 0x41; // ceux de ces pas qui n'enregistrent qu'une fois
        constexpr std::size_t kSwingMask = 0x49;
        constexpr std::size_t kSlideMask = 0x51;
        constexpr std::size_t kTrackLength = 0x59;  // mode « par piste »
        constexpr std::size_t kSwingAmount = 0x5b;
        constexpr std::size_t kLocks = 0x62;        // 64 pas x 32 octets
        constexpr std::size_t kMidiTrigs = 0x09;

        model::PatternScale scaleFromByte (int code) noexcept
        {
            constexpr model::PatternScale kScales[] = {
                model::PatternScale::Two, model::PatternScale::ThreeHalves, model::PatternScale::One,
                model::PatternScale::ThreeQuarters, model::PatternScale::Half, model::PatternScale::OneQuarter,
                model::PatternScale::OneEighth,
            };

            return code >= 0 && code < static_cast<int> (std::size (kScales)) ? kScales[code] : model::PatternScale::One;
        }

        // Ce que les réglages de la part disent des verrous d'une piste.
        struct LockContext
        {
            std::size_t freezeByte = 0;
            unsigned lofiSlots = 0;
            DelayInfo delay;
            TrackTone tone;
            bool sliceMode = false;
            float volumeExcess = 0.0f;
            PlaybackSetup playback;
            std::array<std::uint8_t, 2> fxCodes {};
        };

        // Mode SLICE : la slice d'un pas vient de son STRT, sinon de celui de la piste. Un verrou de
        // sample peut changer le nombre de slices. Rend le nombre de verrous de STRT repris.
        int importSlice (ImportContext& context, const std::uint8_t* locks, const model::TrackSound& sound,
                         model::Step& step, bool sliceMode, const PlaybackSetup& playback, std::uint8_t trackStart)
        {
            if (! playsSamples (sound.machine))
                return 0;

            const auto* lock = step.findLock (model::ParamId::SampleLock);
            const int slot = lock != nullptr ? static_cast<int> (lock->value) - 1 : sound.sampleSlot;
            const int slices = slicesIn (context.project, sliceMode, sound, slot);

            const auto setLoop = [&] (float loop)
            {
                if (loop != sound.param (model::ParamId::Loop))
                    step.setLock (model::ParamId::Loop, loop);
            };

            if (slices <= 0)
            {
                setLoop (playback.loopFor (2.0f)); // sample entier : la boucle que le sample demande (AUTO)
                return 0;
            }

            const bool lengthLocked = playback.lengthInSlices() && locks[kLockStart + 1] != kNoLock;

            if (lengthLocked)
                step.setLock (model::ParamId::SliceCount, sliceCountFromByte (locks[kLockStart + 1]));

            const bool locked = locks[kLockStart] != kNoLock;
            const float slice = sliceFromByte (locked ? locks[kLockStart] : trackStart, slices);

            if (locked || slice != sound.param (model::ParamId::Slice))
                step.setLock (model::ParamId::Slice, slice);

            setLoop (playback.loopFor (loopForSlice (context.project, sound, slot, slice)));
            context.report.sliceLocks += locked ? 1 : 0;
            return (locked ? 1 : 0) + (lengthLocked ? 1 : 0);
        }

        // Verrous d'un pas avec trig : hauteur, slice, vitesse, sample, AMP, reverb et delay repris,
        // les autres comptés.
        void importLocks (ImportContext& context, const std::uint8_t* locks, const model::TrackSound& sound,
                          model::Step& step, const LockContext& part, std::uint8_t trackStart)
        {
            auto& report = context.report;
            const bool thru = sound.machine == model::MachineType::Thru;

            if (locks[kLockPitch] != kNoLock && ! thru) // Thru : l'octet 0 est INAB
            {
                step.setLock (model::ParamId::Pitch, pitchFromByte (locks[kLockPitch]));
                ++report.pitchLocks;
            }

            const int slot = locks[kLockSample] != kNoLock ? locks[kLockSample] : locks[kLockSampleAlt];

            if (slot < kSetSlots)
            {
                step.setLock (model::ParamId::SampleLock, static_cast<float> (slot + 1));
                ++report.sampleLocks;
            }
            else if (sound.machine != model::MachineType::Static && importedFlexSlot (slot) >= 0)
            {
                step.setLock (model::ParamId::SampleLock, static_cast<float> (importedFlexSlot (slot) + 1));
                ++report.sampleLocks;
            }
            else if (slot != kNoLock)
                report.ignore ("sample locks on a recorder");

            auto others = std::count_if (locks + 1, locks + kLockSample - 1,
                                        [] (std::uint8_t v) { return v != kNoLock; });

            if (playsSamples (sound.machine) && locks[kLockRate] != kNoLock)
            {
                const float rate = rateFromByte (locks[kLockRate]);
                step.setLock (model::ParamId::Rate, rate);
                ++report.rateLocks;
                --others;
            }

            const auto set = [&] (model::ParamId id, float value) { step.setLock (id, value); };

            if (thru)
                others -= importThruLocks (locks, set) - (locks[0] != kNoLock ? 1 : 0);

            if (playsSamples (sound.machine))
            {
                others -= importRetrigLocks (locks, set);
                others -= importRangeLocks (locks, part.playback, set);
            }

            others -= importLofiLocks (locks, part.lofiSlots, set);
            others -= importKnobLocks (locks, part.fxCodes, set);
            others -= importSlice (context, locks, sound, step, part.sliceMode, part.playback, trackStart);

            const int balance = importBalanceLock (locks, set);
            report.balanceLocks += balance;
            others -= balance;

            const auto tone = toneLocks (locks, part.tone);

            for (int i = 0; i < tone.count; ++i)
                set (tone.items[static_cast<std::size_t> (i)].first, tone.items[static_cast<std::size_t> (i)].second);

            report.reverbLocks += tone.reverb;
            others -= tone.consumed;

            const bool frozen = part.freezeByte != 0 && locks[part.freezeByte] == 0; // SEND à 0 sur un répéteur : gelé

            if (frozen)
            {
                step.setLock (model::ParamId::Freeze, 1.0f);
                --others;
            }

            const int amp = importAmpLocks (locks, part.volumeExcess, set);
            report.ampLocks += amp;
            others -= amp;

            const int delayDone = importDelayLocks (locks, part.delay, set);
            int delay = countDelayLocks (locks, part.delay);

            // SEND à 0 d'un répéteur : déjà devenu un freeze.
            if (frozen && countDelayLocks (locks, part.delay) > 0)
                --delay;

            report.delayLocks += delayDone;
            report.ignore ("delay p-locks (filter, width or repeater)", delay - delayDone);
            report.ignore ("p-locks (other settings)", static_cast<int> (others) - delay);
        }

        // Un trig Lock ne change que la note en cours : hauteur, volume, balance, filtre, EQ, effets, LFO.
        // Ce qui n'agit qu'au départ d'une note (sample, slice, début, boucle, enveloppe...) est retiré.
        void dropNoteOnlyLocks (ImportContext& context, model::Step& step)
        {
            using model::ParamId;
            constexpr ParamId kNoteOnly[] = { ParamId::SampleLock, ParamId::Slice, ParamId::SliceCount, ParamId::Start, ParamId::Length,
                                              ParamId::Loop, ParamId::Stretch, ParamId::Rate, ParamId::Attack,
                                              ParamId::Decay, ParamId::Sustain, ParamId::Release, ParamId::Gate,
                                              ParamId::RetrigCount, ParamId::RetrigTime };
            int dropped = 0;

            for (const auto id : kNoteOnly)
                dropped += step.removeLock (id) ? 1 : 0;

            context.report.ignore ("trigless lock settings that only act at the start of a note", dropped > 0 ? 1 : 0);
        }

        void importTrack (ImportContext& context, std::span<const std::uint8_t> block, model::Pattern& pattern,
                          const model::Part& part, int destination, const LockContext& locksFrom, std::uint8_t trackStart)
        {
            auto& report = context.report;
            const auto trigs = readStepMask (block, kTrigs);

            const auto trigless = readStepMask (block, kTriglessMask);
            const auto oneShots = readStepMask (block, kOneShotMask);
            const auto lockOnly = readStepMask (block, kLockOnlyMask);
            const auto slides = readStepMask (block, kSlideMask);

            for (int s = 0; s < kSetSteps; ++s)
            {
                const auto* locks = block.data() + kLocks + static_cast<std::size_t> (s) * kLockBytes;

                if ((trigs >> s & 1u) == 0)
                {
                    const bool locked = std::any_of (locks, locks + kLockBytes, [] (std::uint8_t v) { return v != kNoLock; });

                    const bool retriggers = (trigless >> s & 1u) != 0; // trigless trig, avec ou sans p-locks

                    if (retriggers || (locked && (lockOnly >> s & 1u) != 0)) // sinon trigless lock : un trig Lock
                    {
                        auto& step = pattern.step (destination, s);
                        step.trig = retriggers ? model::TrigType::Trigless : model::TrigType::Lock;

                        if (locked)
                        {
                            importLocks (context, locks, part.track (destination), step, locksFrom, trackStart);
                            dropNoteOnlyLocks (context, step);
                        }

                        importTrigSettings (context, block, s, step);
                        ++(retriggers ? report.triglessTrigs : report.lockTrigs);
                    }
                    else
                        report.ignore ("p-locks on a step without trig", locked ? 1 : 0);

                    continue;
                }

                auto& step = pattern.step (destination, s);
                step.trig = model::TrigType::Sample;
                step.slide = (slides >> s & 1u) != 0;
                step.oneShot = (oneShots >> s & 1u) != 0;
                report.oneShotTrigs += step.oneShot ? 1 : 0;
                ++report.trigs;
                importLocks (context, locks, part.track (destination), step, locksFrom, trackStart);
                importTrigSettings (context, block, s, step);
            }
        }

        // Swing : le dosage du pattern est celui qui décale le plus de trigs (le plus fort à égalité) ;
        // les pistes jouées qui en ont un autre le gardent en propre. Les trigs de swing choisis pas à
        // pas ne sont pas repris : DecaTrack décale les pas pairs.
        void importSwing (ImportContext& context, const SetBank& bank, int p, model::Pattern& pattern)
        {
            constexpr std::uint64_t kEvenSteps = 0xaaaaaaaaaaaaaaaaull;
            std::array<int, kSetTracks> amounts {}, moved {};
            std::array<bool, kSetTracks> played {};

            for (int t = 0; t < kSetTracks; ++t)
            {
                const auto block = bank.track (p, t);
                const auto trigs = readStepMask (block, kTrigs);
                const auto i = static_cast<std::size_t> (t);
                amounts[i] = block[kSwingAmount];
                moved[i] = std::popcount (trigs & kEvenSteps);
                played[i] = trigs != 0;
                context.report.ignore ("swing trigs chosen step by step: even steps used",
                                       moved[i] > 0 && amounts[i] != 0 && readStepMask (block, kSwingMask) != kEvenSteps ? 1 : 0);
            }

            int chosen = 0, weight = 0;

            for (int t = 0; t < kSetTracks; ++t)
            {
                const int amount = amounts[static_cast<std::size_t> (t)];
                int total = 0;

                for (int other = 0; other < kSetTracks; ++other)
                    total += amounts[static_cast<std::size_t> (other)] == amount ? moved[static_cast<std::size_t> (other)] : 0;

                if (total > weight || (total == weight && total > 0 && amount > chosen))
                {
                    chosen = amount;
                    weight = total;
                }
            }

            pattern.setSwing (model::kMinSwing + chosen);

            for (int t = 0; t < kSetTracks; ++t)
            {
                const auto i = static_cast<std::size_t> (t);

                if (! played[i])
                    continue;

                if (amounts[i] != chosen)
                    pattern.setTrackSwing (context.destinationTrack (t), model::kMinSwing + amounts[i]);

                context.report.ignore ("swing above 75 % limited to 75 %", amounts[i] > model::kMaxSwing - model::kMinSwing ? 1 : 0);
            }
        }

        std::uint64_t recordMask (std::span<const std::uint8_t> block, int input) noexcept
        {
            return readStepMask (block, kRecordMasks + 8 * static_cast<std::size_t> (input));
        }

        // Après les trigs de lecture : un pas enregistre quelle que soit l'entrée ; « une fois » : one-shot.
        void importRecordTrigs (ImportContext& context, std::span<const std::uint8_t> block, model::Pattern& pattern,
                                int destination, unsigned& inputs)
        {
            auto& report = context.report;
            const auto ab = recordMask (block, 0), cd = recordMask (block, 1), internal = recordMask (block, 2);
            const auto once = readStepMask (block, kOneShotRecordMask);

            for (int s = 0; s < kSetSteps; ++s)
            {
                if (((ab | cd | internal) >> s & 1u) == 0)
                    continue;

                auto& step = pattern.step (destination, s);
                step.record = true;
                step.recordOneShot = (once >> s & 1u) != 0;
                report.oneShotTrigs += step.recordOneShot ? 1 : 0;
                ++report.recordTrigs;
                inputs |= (ab >> s & 1u) | (cd >> s & 1u) << 1 | (internal >> s & 1u) << 2;
            }
        }

        bool hasTrigs (const SetBank& bank, int pattern, int t)
        {
            const auto block = bank.track (pattern, t);
            return (readStepMask (block, kTrigs) | readStepMask (block, kTriglessMask) | recordMask (block, 0)
                    | recordMask (block, 1) | recordMask (block, 2)) != 0;
        }

        // Réglages des recorders des pistes qui enregistrent par trig (RECORDING SETUP) ; la source de SRC3 n'est pas lue.
        void applyRecordInputs (ImportContext& context, const SetBank& bank, int bankIndex)
        {
            for (int p = 0; p < kSetParts; ++p)
                for (int t = 0; t < kSetTracks; ++t)
                {
                    const auto inputs = context.recordInputs[static_cast<std::size_t> (p)][static_cast<std::size_t> (t)];

                    if (inputs == 0)
                        continue;

                    auto& sound = context.project.editPart (bankIndex, p).track (context.destinationTrack (t));
                    importRecorderSetup (context.report, sound, bank.part (p), t, inputs, true, context.masterTrack);
                    auto& report = context.report;

                    if ((inputs & 4u) != 0)
                    {
                        if (sound.param (model::ParamId::RecSource2) == 0.0f) // SRC3 sur « - » : le mix principal
                        {
                            sound.setParam (model::ParamId::RecSource2, 1.0f);
                            report.ignore ("source of the SRC3 record trigs: main mix used");
                        }

                        if ((inputs & 3u) == 0)
                            sound.setParam (model::ParamId::RecSource, static_cast<float> (model::InputSource::None));
                    }
                }
        }
    }

    UsedTracks findUsedTracks (const SetBank& bank, bool masterTrack)
    {
        UsedTracks used {};

        for (int p = 0; p < kSetPatterns; ++p)
            for (int t = 0; t < kSetTracks; ++t)
                if (hasTrigs (bank, p, t))
                    used[static_cast<std::size_t> (bank.settings (p).part)] |= 1u << t;

        if (masterTrack) // sans trigs, la piste master traite pourtant tout le mix
            for (auto& tracks : used)
                tracks |= tracks != 0 ? 1u << (kSetTracks - 1) : 0u;

        return used;
    }

    void importPatterns (ImportContext& context, const SetBank& bank, int bankIndex)
    {
        auto& report = context.report;

        context.recordInputs = {};
        context.trigSettings = bank.hasTrigSettings();

        for (int p = 0; p < kSetPatterns; ++p)
        {
            const auto settings = bank.settings (p);
            auto& pattern = context.project.editPattern (bankIndex, p);
            pattern.setPartIndex (settings.part);

            if (context.patternTempo)
                pattern.setTempo (settings.tempo);

            if (settings.perTrack)
            {
                pattern.setLength (settings.masterLength);
                pattern.setScale (scaleFromByte (settings.masterScale));
                pattern.setInfinite (settings.masterInfinite);
            }
            else
            {
                pattern.setLength (settings.length);
                pattern.setScale (scaleFromByte (settings.scale));
            }

            bool used = false;
            int longest = 1;

            for (int t = 0; t < kSetTracks; ++t)
            {
                const auto midi = readStepMask (bank.midiTrack (p, t), kMidiTrigs);
                report.ignore ("MIDI tracks with trigs (ignored)", midi != 0 ? 1 : 0);

                const auto block = bank.track (p, t);
                const int destination = context.destinationTrack (t);
                used = used || hasTrigs (bank, p, t);

                if (settings.perTrack)
                {
                    pattern.setTrackLength (destination, block[kTrackLength]);
                    longest = std::max<int> (longest, block[kTrackLength]);

                    // Une piste à la vitesse maîtresse la suit ; les autres gardent la leur.
                    if (block[kTrackLength + 1] != settings.masterScale && block[kTrackLength + 1] <= 6)
                        pattern.setTrackScale (destination, static_cast<int> (scaleFromByte (block[kTrackLength + 1])));
                }

                const auto p4 = static_cast<std::size_t> (settings.part);
                const auto track = static_cast<std::size_t> (t);
                const LockContext locksFrom { context.freezeByte[p4][track], context.lofiSlots[p4][track],
                                              context.delays[p4][track], context.tones[p4][track], context.sliceMode[p4][track],
                                              context.volumeExcess[track], context.playback[p4][track],
                                              context.fxCodes[p4][track] };
                const auto& part = context.project.part (bankIndex, pattern.partIndex);

                importTrack (context, block, pattern, part, destination, locksFrom,
                             trackStart (bank.part (settings.part), t, part.track (destination).machine));
                importRecordTrigs (context, block, pattern, destination,
                                   context.recordInputs[static_cast<std::size_t> (settings.part)][static_cast<std::size_t> (t)]);
            }

            // Longueur maîtresse infinie : le pattern change à la fin de sa plus longue piste, sur demande.
            if (settings.perTrack && settings.masterInfinite)
                pattern.setLength (std::min (longest, model::kMaxSteps));

            report.ignore ("pattern chain-after setting (coding unknown): not read", used && settings.chainByte != 0 ? 1 : 0);
            importSwing (context, bank, p, pattern);
            report.patterns += used ? 1 : 0;
        }

        applyRecordInputs (context, bank, bankIndex);
    }
}
