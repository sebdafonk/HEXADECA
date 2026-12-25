#pragma once

// Interne à l'import : ce que partagent SetImport.cpp, ImportParts.cpp et ImportPatterns.cpp.

#include "ImportFxKnobs.h"
#include "ImportPlayback.h"
#include "ImportTone.h"

#include <decatrack/core/external/SetFiles.h>
#include <decatrack/core/external/SetImport.h>
#include <decatrack/core/fx/FxKnobs.h>
#include <decatrack/core/model/Params.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <set>
#include <span>

namespace decatrack::external
{
    // Réglages par pas ou par scène : 32 octets, dans l'ordre lecture, LFO, AMP, effet 1, effet 2
    // (6 chacun), puis les deux octets du verrou de sample. 0xFF : pas de lock.
    inline constexpr std::size_t kLockBytes = 32;
    inline constexpr std::size_t kLockPitch = 0;
    inline constexpr std::size_t kLockStart = 1; // STRT : la slice jouée en mode SLICE
    inline constexpr std::size_t kLockRate = 3; // RATE : machines Flex et Static seulement
    inline constexpr std::size_t kLockRetrig = 4, kLockRetrigTime = 5; // RTRG, RTIM : idem
    inline constexpr std::size_t kLockSample = 31;
    inline constexpr std::size_t kLockSampleAlt = 30; // jamais vu dans les fichiers étudiés
    inline constexpr std::uint8_t kNoLock = 0xff;
    inline constexpr std::size_t kLockAmp = 12;     // page AMP : ATK, HOLD, REL, VOL, BAL, -
    inline constexpr std::size_t kLockBalance = 16; // BAL de la page AMP
    inline constexpr std::size_t kAmpAttack = 0, kAmpHold = 1, kAmpRelease = 2, kAmpVolume = 3, kAmpBalance = 4, kAmpXvolume = 5;
    inline constexpr std::uint8_t kInfinite = 127;  // HOLD ou REL sans fin
    inline constexpr std::size_t kTrigMask = 0x09, kLockOnlyMask = 0x19, kLockTable = 0x62; // dans un bloc de piste
    inline constexpr std::size_t kTriglessMask = 0x11; // trigless trigs (sens supposé : jamais vu)

    // Positions dans un bloc Part.
    inline constexpr std::size_t kPartLevels = 0x1b;   // (mix, cue) par piste
    inline constexpr std::size_t kPartParams = 0x123;  // LFO, AMP, effet 1, effet 2 (6 chacun)
    inline constexpr std::size_t kPartParamsStride = 24;
    inline constexpr std::size_t kPartAmp = kPartParams + 6;
    inline constexpr std::size_t kPartScenes = 1643;   // 16 scènes x 8 pistes x 32 octets
    inline constexpr std::size_t kLockFx = 18; // premier réglage de l'effet 1 dans un verrou (6 par effet)

    // Lo-Fi de la machine (DIST, -, AMF, SRR, BRR, AMD) : les réglages qui ont un équivalent.
    struct LofiKnob { std::size_t source; int knob; };
    inline constexpr std::array<LofiKnob, 3> kLofiKnobs { { { 0, 2 }, { 3, 1 }, { 4, 0 } } }; // DRIV, SRAT, BITS
    inline float lofiValue (std::uint8_t value) noexcept { return static_cast<float> (value) / 127.0f; }

    // Delays d'une piste d'une part (bit 0 : FX1, bit 1 : FX2) : présents sur la machine, repris avec
    // leurs verrous (ni répéteur ni inaudibles), et ce qu'il faut pour convertir ces verrous.
    struct DelayInfo
    {
        unsigned present = 0, imported = 0;
        bool sync = false;
        std::uint8_t dir = 0;
    };

    struct ImportContext
    {
        model::Project& project;
        ImportReport& report;
        bool masterTrack = false;
        bool patternTempo = false;
        bool trigSettings = false; // bank en cours : conditions et micro-timing lisibles

        // Bank en cours, par part et piste source : octet SEND (dans les verrous d'un pas ou d'une
        // scène) d'un delay en répéteur ; 0 : pas de répéteur. SEND à 0 : la boucle est gelée.
        std::array<std::array<std::size_t, kSetTracks>, kSetParts> freezeByte {};

        // Bank en cours : effets d'une piste source qui sont un Lo-Fi (bit 0 : FX1, bit 1 : FX2).
        std::array<std::array<unsigned, kSetTracks>, kSetParts> lofiSlots {};

        // Bank en cours, par part et piste source : filtre, reverbs et LFO repris.
        std::array<std::array<TrackTone, kSetTracks>, kSetParts> tones {};

        // Bank en cours, par part et piste source : ses delays.
        std::array<std::array<DelayInfo, kSetTracks>, kSetParts> delays {};

        // Par piste source, pour tout le projet : dB passés des VOL au mixeur (voir importLevels).
        std::array<float, kSetTracks> volumeExcess {};

        // Bank en cours, par part et piste source : mode SLICE (page SETUP de la machine).
        std::array<std::array<bool, kSetTracks>, kSetParts> sliceMode {};

        // Bank en cours, par part et piste source : réglages de lecture de la page SETUP (LOOP, TSTR, RATE...).
        std::array<std::array<PlaybackSetup, kSetTracks>, kSetParts> playback {};

        // Bank en cours, par part et piste source : code de l'effet de chaque slot (verrous des réglages d'effets).
        std::array<std::array<std::array<std::uint8_t, 2>, kSetTracks>, kSetParts> fxCodes {};

        // Bank en cours, par part et piste source : entrées enregistrées par ses trigs d'enregistrement
        // (bit 0 : A/B, bit 1 : C/D, bit 2 : SRC3).
        std::array<std::array<unsigned, kSetTracks>, kSetParts> recordInputs {};

        // Piste DecaTrack d'une piste source : la piste master va sur la dernière piste.
        int destinationTrack (int sourceTrack) const noexcept
        {
            return masterTrack && sourceTrack == kSetTracks - 1 ? kNumTracks - 1 : sourceTrack;
        }
    };

    // Slot DecaTrack d'un slot Flex du Set : les enregistreurs, après les fichiers, deviennent les
    // recorders R1.. (module 2.9) ; -1 : rien.
    inline int importedFlexSlot (int slot) noexcept
    {
        if (slot >= 0 && slot < kSetSlots)
            return slot;

        const int recorder = slot - kSetSlots;
        return recorder >= 0 && recorder < kNumRecorderSlots ? recorderSlot (recorder) : -1;
    }

    // PTCH : 64 = 0 demi-ton, 5 pas par demi-ton.
    inline float pitchFromByte (std::uint8_t value) noexcept
    {
        return (static_cast<float> (value) - 64.0f) / 5.0f;
    }

    // Les octets 0..5 des réglages de lecture ne sont PTCH, ..., RATE que pour ces machines.
    inline bool playsSamples (model::MachineType machine) noexcept
    {
        return machine == model::MachineType::Flex || machine == model::MachineType::Static;
    }

    // RATE : 127 = x1, 64 = à l'arrêt, 0 = x1 à l'envers.
    inline float rateFromByte (std::uint8_t value) noexcept
    {
        const int offset = value - 64;
        return static_cast<float> (offset) / (offset < 0 ? 64.0f : 63.0f);
    }

    // RTIM : 79, la valeur d'origine, pris pour un pas (supposé).
    inline float retrigStepsFromByte (std::uint8_t value) noexcept
    {
        return std::clamp ((static_cast<float> (value) + 1.0f) / 80.0f, 0.125f, 16.0f);
    }

    inline float retrigCountFromByte (std::uint8_t value) noexcept
    {
        return static_cast<float> (std::min<int> (value, 64));
    }

    // Verrous de RTRG et RTIM d'un pas ou d'une scène ; rend le nombre repris.
    template <typename Set>
    int importRetrigLocks (const std::uint8_t* locks, Set&& set)
    {
        int count = 0;

        if (locks[kLockRetrig] != kNoLock)
        {
            set (model::ParamId::RetrigCount, retrigCountFromByte (locks[kLockRetrig]));
            ++count;
        }

        if (locks[kLockRetrigTime] != kNoLock)
        {
            set (model::ParamId::RetrigTime, retrigStepsFromByte (locks[kLockRetrigTime]));
            ++count;
        }

        return count;
    }

    // BAL : 64 = centre, comme RATE pour la conversion (0 = à gauche, 127 = à droite).
    inline float panFromByte (std::uint8_t value) noexcept { return rateFromByte (value); }

    // STRT en mode SLICE : deux positions par slice (vérifié sur les projets de l'utilisateur).
    inline float sliceFromByte (std::uint8_t value, int slices) noexcept
    {
        return static_cast<float> (std::min (value / 2, slices - 1) + 1);
    }

    // Slices du sample qu'une piste en mode SLICE lit dans ce slot ; 0 : STRT n'est pas une slice.
    inline int slicesIn (const model::Project& project, bool sliceMode, const model::TrackSound& sound, int slot) noexcept
    {
        return sliceMode && playsSamples (sound.machine) ? project.sampleSetup (sound.machine, slot).slices : 0;
    }

    // La machine ne boucle que les slices qui ont un point de boucle ; DecaTrack bouclerait la slice
    // entière. Valeur de Loop pour la slice jouée : AUTO ou OFF.
    inline float loopForSlice (const model::Project& project, const model::TrackSound& sound, int slot, float slice) noexcept
    {
        const auto& setup = project.sampleSetup (sound.machine, slot);
        const int index = model::sliceIndex (setup, slice);
        const bool loops = index >= 0 && index < static_cast<int> (setup.points.size())
                           && setup.points[static_cast<std::size_t> (index)].loop >= 0.0f;
        return loops ? 2.0f : 0.0f;
    }

    // Verrous (pas ou scène) des Lo-Fi d'une piste : set (paramètre, valeur). Nombre de verrous repris.
    template <typename Set>
    int importLofiLocks (const std::uint8_t* locks, unsigned slots, Set&& set)
    {
        int count = 0;

        for (int slot = 0; slot < model::kNumFxSlots; ++slot)
            if ((slots >> slot & 1u) != 0)
                for (const auto& k : kLofiKnobs)
                    if (const auto value = locks[kLockFx + 6 * static_cast<std::size_t> (slot) + k.source]; value != kNoLock)
                    {
                        set (model::fxKnobParam (slot, k.knob), lofiValue (value));
                        ++count;
                    }

        return count;
    }

    // Verrou de balance d'un pas ou d'une scène ; rend le nombre repris.
    template <typename Set>
    int importBalanceLock (const std::uint8_t* locks, Set&& set)
    {
        if (locks[kLockBalance] == kNoLock)
            return 0;

        set (model::ParamId::Pan, panFromByte (locks[kLockBalance]));
        return 1;
    }

    // Verrous de chaque pas à trig et de chaque scène d'une piste, pour les patterns d'une part.
    template <typename Visit>
    void forEachLock (const SetBank& bank, int part, int t, Visit&& visit)
    {
        for (int pattern = 0; pattern < kSetPatterns; ++pattern)
            if (bank.settings (pattern).part == part)
            {
                const auto block = bank.track (pattern, t);
                // Pas à trig, et pas à verrous seuls (trigless lock : masque 0x19 ; trigless trig : 0x11).
                const auto trigs = readStepMask (block, kTrigMask) | readStepMask (block, kLockOnlyMask)
                                   | readStepMask (block, kTriglessMask);

                for (int s = 0; s < kSetSteps; ++s)
                    if ((trigs >> s & 1u) != 0)
                        visit (block.data() + kLockTable + static_cast<std::size_t> (s) * kLockBytes);
            }

        for (int s = 0; s < kSetScenes; ++s)
            visit (bank.part (part).data() + kPartScenes + static_cast<std::size_t> (s * kSetTracks + t) * kLockBytes);
    }

    // ImportFxKnobs.cpp : effets repris avec leurs réglages (table dans ImportFxKnobs.h) et EQ.
    void importKnobEffect (ImportContext& context, model::TrackSound& sound, int slot, std::uint8_t code,
                           const std::uint8_t* values, bool used);
    void importEq (ImportContext& context, model::TrackSound& sound, int slot, const std::uint8_t* values,
                   const std::uint8_t* setup, bool used);

    // ImportLive.cpp : machines sans sample, enregistreurs et mixeur.
    float unitFromByte (std::uint8_t value) noexcept; // volume 0..127 (64 = 0 dB) -> 0..1 de model::inputGainFromUnit
    float unitToDb (float unit) noexcept;
    model::InputSource inputFromByte (std::uint8_t value, int pair) noexcept;
    void importThru (ImportReport& report, model::TrackSound& sound, const std::uint8_t* main, bool used);
    void importPickup (ImportReport& report, model::TrackSound& sound, const std::uint8_t* main, bool used);
    // inputs : paires lues par les trigs d'enregistrement (bit 0 A B, bit 1 C D, bit 2 SRC3) ; 0 : un Pickup.
    void importRecorderGains (model::Project& project, const SetText& text);
    // masterTrack : SRC3 sur la piste 8, master, enregistre le mix principal (MAIN).
    void importRecorderSetup (ImportReport& report, model::TrackSound& sound, std::span<const std::uint8_t> part, int t,
                              unsigned inputs, bool used, bool masterTrack);
    void importMixer (model::Project& project, ImportReport& report, const SetMixer& mixer);

    // Verrous d'une machine Thru : INAB (octet 0), VOL (1), INCD (3), VOL (4). Rend le nombre de verrous repris.
    template <typename Set>
    int importThruLocks (const std::uint8_t* locks, Set&& set)
    {
        using model::ParamId;
        int count = 0;
        const auto take = [&] (std::size_t index, ParamId id, float value)
        {
            if (locks[index] != kNoLock)
            {
                set (id, value);
                ++count;
            }
        };

        take (0, ParamId::InSource, static_cast<float> (inputFromByte (locks[0], 0)));
        take (1, ParamId::InGain, unitFromByte (locks[1]));
        take (3, ParamId::InSource2, static_cast<float> (inputFromByte (locks[3], 1)));
        take (4, ParamId::InGain2, unitFromByte (locks[4]));
        return count;
    }

    // Change le type d'un slot d'effet, avec les réglages d'origine de DecaTrack.
    void setFx (model::TrackSound& sound, int slot, fx::FxType type);

    // ImportAmp.cpp : conversions approchées de la page AMP, et niveaux de piste.
    float ampVolumeDb (std::uint8_t value) noexcept;
    float volumeParam (std::uint8_t value, float excessDb) noexcept;
    float attackMs (std::uint8_t value) noexcept;
    float releaseMs (std::uint8_t value) noexcept;
    float holdToGate (std::uint8_t hold) noexcept;
    void importAmp (model::TrackSound& sound, const std::uint8_t* amp, float excessDb);

    // ImportDelay.cpp. sent : un verrou de pas ou de scène monte SEND au-dessus de 0.
    float delayTimeKnob (std::uint8_t value) noexcept;
    float delayMixKnob (std::uint8_t volume, std::uint8_t dir) noexcept;
    void importDelay (ImportContext& context, model::TrackSound& sound, int slot, const std::uint8_t* values,
                      const std::uint8_t* setup, bool used, bool sent, DelayInfo& delay);

    // ImportTrigs.cpp : condition et micro-timing d'un pas à trig.
    void importTrigSettings (ImportContext& context, std::span<const std::uint8_t> block, int step, model::Step& target);

    // ATK, HOLD, REL et VOL dans les verrous d'un pas ou d'une scène. Rend le nombre repris.
    template <typename Set>
    int importAmpLocks (const std::uint8_t* locks, float excessDb, Set&& set)
    {
        using model::ParamId;
        const auto* amp = locks + kLockAmp;
        int count = 0;
        const auto take = [&] (std::size_t index, ParamId id, float value)
        {
            if (amp[index] != kNoLock)
            {
                set (id, value);
                ++count;
            }
        };

        take (kAmpAttack, ParamId::Attack, attackMs (amp[kAmpAttack]));
        take (kAmpHold, ParamId::Gate, holdToGate (amp[kAmpHold]));
        take (kAmpRelease, ParamId::Release, releaseMs (amp[kAmpRelease]));
        take (kAmpVolume, ParamId::Volume, volumeParam (amp[kAmpVolume], excessDb));
        return count;
    }

    // SEND, VOL, FB et TIME (synchronisé) des delays repris. Rend le nombre de verrous repris.
    template <typename Set>
    int importDelayLocks (const std::uint8_t* locks, const DelayInfo& delay, Set&& set)
    {
        int count = 0;

        for (int slot = 0; slot < model::kNumFxSlots; ++slot)
        {
            if ((delay.imported >> slot & 1u) == 0)
                continue;

            const auto* knobs = locks + kLockFx + 6 * static_cast<std::size_t> (slot);
            const auto take = [&] (int index, model::ParamId id, float value)
            {
                if (knobs[index] != kNoLock)
                {
                    set (id, value);
                    ++count;
                }
            };

            if (delay.sync)
                take (0, model::fxKnobParam (slot, 0), delayTimeKnob (knobs[0]));

            take (1, model::fxKnobParam (slot, 1), static_cast<float> (knobs[1]) / 127.0f);
            take (2, model::fxKnobParam (slot, 5), delayMixKnob (knobs[2], delay.dir));
            take (5, model::ParamId::DelaySend, static_cast<float> (knobs[5]) / 127.0f);
        }

        return count;
    }

    // Tous les verrous d'un effet delay présent (repris ou non).
    inline int countDelayLocks (const std::uint8_t* locks, const DelayInfo& delay) noexcept
    {
        int count = 0;

        for (std::size_t slot = 0; slot < 2; ++slot)
            if ((delay.present >> slot & 1u) != 0)
                for (std::size_t k = kLockFx + 6 * slot; k < kLockFx + 6 * slot + 6; ++k)
                    count += locks[k] != kNoLock ? 1 : 0;

        return count;
    }

    // Pistes qui ont des trigs, par part (bit = piste source) : le rapport ne signale que leurs
    // réglages non repris.
    using UsedTracks = std::array<unsigned, kSetParts>;

    // Un bank qui a des trigs, lu avant l'import : les niveaux de piste valent pour tout le projet.
    struct LoadedBank
    {
        int index = 0;
        SetBank bank;
        UsedTracks used {};
    };

    void importLevels (ImportContext& context, std::span<const LoadedBank> banks, int selectedBank, int selectedPattern);
    void importParts (ImportContext& context, const SetBank& bank, int bankIndex, const UsedTracks& used);
    void importPatterns (ImportContext& context, const SetBank& bank, int bankIndex);
    // STRT de la page de lecture d'une piste source (bloc Part).
    std::uint8_t trackStart (std::span<const std::uint8_t> part, int t, model::MachineType machine) noexcept;
    // masterTrack : la piste 8 traite le mix, elle compte comme jouée dès que sa part l'est.
    UsedTracks findUsedTracks (const SetBank& bank, bool masterTrack);
}
