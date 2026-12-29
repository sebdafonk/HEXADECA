#pragma once

// Interne à l'import et à l'export : positions dans les fichiers d'un Set externe, établies sur les
// fichiers de l'utilisateur (docs/etudes/import-set-externe.md). Une seule table pour la lecture et
// l'écriture.

#include <decatrack/core/external/SetFiles.h>

#include <cstddef>
#include <cstdint>

namespace decatrack::external
{
    // ---- fichiers binaires : en-tête, somme de contrôle en fin -----------------------------------
    inline constexpr std::size_t kHeaderBytes = 22;   // « FORM », « DPS1.... », version en dernier octet
    inline constexpr std::size_t kChecksumBytes = 2;  // somme des octets depuis kChecksumFrom
    inline constexpr std::size_t kChecksumFrom = 16;

    // ---- bankNN ----------------------------------------------------------------------------------
    inline constexpr std::size_t kPatternHeaderBytes = 8; // « PTRN » + 4
    // Réglages en fin de pattern : après les 8 pistes audio et les 8 pistes MIDI.
    inline constexpr std::size_t kSettingsOffset = kPatternHeaderBytes + kSetTracks * (kSetTrackBytes + kSetMidiTrackBytes);
    inline constexpr std::size_t kSettingsBytes130 = 8, kSettingsBytes140 = 12; // 1.40 : tempo en fin
    inline constexpr std::size_t kPartCount = 8;       // 4 en cours + 4 sauvegardées
    inline constexpr std::size_t kBankPartFlags = 5;   // 4 « sauvegardée », 1 « modifiée »
    inline constexpr std::size_t kPartNameBytes = 7;   // « ONE », « TWO »...

    // ---- bloc de piste audio d'un pattern --------------------------------------------------------
    inline constexpr std::size_t kTrackIndex = 0x08;
    inline constexpr std::size_t kTrigMask = 0x09;          // masques 64 bits, gros-boutistes
    inline constexpr std::size_t kTriglessMask = 0x11;      // trigless trigs (sens supposé : jamais vu)
    inline constexpr std::size_t kLockOnlyMask = 0x19;      // trigless locks
    inline constexpr std::size_t kOneShotMask = 0x21;       // one-shot de lecture (sens supposé : jamais vu)
    inline constexpr std::size_t kRecordMasks = 0x29;       // REC1 (A/B), REC2 (C/D), REC3 (SRC3)
    inline constexpr std::size_t kOneShotRecordMask = 0x41;
    inline constexpr std::size_t kSwingMask = 0x49;
    inline constexpr std::size_t kSlideMask = 0x51;
    inline constexpr std::size_t kTrackLength = 0x59;       // puis la vitesse (mode « par piste »)
    inline constexpr std::size_t kSwingAmount = 0x5b;
    inline constexpr std::size_t kLockTable = 0x62;         // 64 pas x 32 octets
    inline constexpr std::size_t kTrigSettings = 0x8a2;     // 2 octets par pas

    // ---- bloc de piste MIDI d'un pattern ---------------------------------------------------------
    inline constexpr std::size_t kMidiSwingMask = 0x21;
    inline constexpr std::size_t kMidiSlideMask = 0x29;
    inline constexpr std::size_t kMidiTrackLength = 0x31;   // puis la vitesse, puis le swing
    inline constexpr std::size_t kMidiSwingAmount = 0x33;
    inline constexpr std::size_t kMidiLockTable = 0x39;
    inline constexpr std::size_t kMidiTrigSettings = 0x839;

    // ---- réglages d'un pas ou d'une scène --------------------------------------------------------
    // 32 octets, dans l'ordre lecture, LFO, AMP, effet 1, effet 2 (6 chacun), puis les deux octets
    // du verrou de sample. 0xFF : pas de lock.
    inline constexpr std::size_t kLockBytes = 32;
    inline constexpr std::size_t kLockPitch = 0;
    inline constexpr std::size_t kLockStart = 1; // STRT : la slice jouée en mode SLICE
    inline constexpr std::size_t kLockLength = 2;
    inline constexpr std::size_t kLockRate = 3; // RATE : machines Flex et Static seulement
    inline constexpr std::size_t kLockRetrig = 4, kLockRetrigTime = 5; // RTRG, RTIM : idem
    inline constexpr std::size_t kLockLfoSpeed = 6, kLockLfoDepth = 9;
    inline constexpr std::size_t kLockAmp = 12;     // page AMP : ATK, HOLD, REL, VOL, BAL, -
    inline constexpr std::size_t kLockBalance = 16; // BAL de la page AMP
    inline constexpr std::size_t kLockFx = 18;      // premier réglage de l'effet 1 (6 par effet)
    inline constexpr std::size_t kLockSampleAlt = 30; // jamais vu dans les fichiers étudiés
    inline constexpr std::size_t kLockSample = 31;
    inline constexpr std::uint8_t kNoLock = 0xff;
    inline constexpr std::size_t kAmpAttack = 0, kAmpHold = 1, kAmpRelease = 2, kAmpVolume = 3, kAmpBalance = 4, kAmpXvolume = 5;
    inline constexpr std::uint8_t kInfinite = 127;  // HOLD ou REL sans fin

    // ---- bloc Part -------------------------------------------------------------------------------
    inline constexpr std::size_t kPartIndexByte = 8;
    inline constexpr std::size_t kFx1Types = 9, kFx2Types = 17;  // un octet par piste
    inline constexpr std::size_t kSideScenes = 0x19;             // scène de A, puis de B
    inline constexpr std::size_t kPartLevels = 0x1b;             // (mix, cue) par piste
    inline constexpr std::size_t kMachines = 0x2b;               // un octet par piste
    inline constexpr std::size_t kPlayback = 0x33;               // 5 machines x 6 réglages par piste
    inline constexpr std::size_t kPlaybackStride = 30;
    inline constexpr std::size_t kPartParams = 0x123;            // LFO, AMP, effet 1, effet 2 (6 chacun)
    inline constexpr std::size_t kPartParamsStride = 24;
    inline constexpr std::size_t kPartAmp = kPartParams + 6;
    inline constexpr std::size_t kPlaybackSetup = 0x1e3;         // XLOOP, SLIC, LEN, RATE, TSTR, TSNS : 5 machines
    inline constexpr std::size_t kSetupSlice = 1;
    inline constexpr std::size_t kSlots = 0x2d3;                 // Static, Flex, ?, ?, enregistreur
    inline constexpr std::size_t kSlotsStride = 5;
    inline constexpr std::size_t kTrackSetups = 0x2fb;           // LFO (PMTR, WAVE), AMP, effet 1, effet 2, LFO (MULT, TRIG)
    inline constexpr std::size_t kTrackSetupsStride = 30;
    inline constexpr std::size_t kSetupLfoDest = 0, kSetupLfoWave = 3, kSetupFx = 12, kSetupLfoMult = 24, kSetupLfoTrig = 27;
    inline constexpr std::size_t kMidiParams = 0x3eb;            // 8 pistes x 32 octets (NOTE, LFO, ARP, CTRL1, CTRL2, on/off)
    inline constexpr std::size_t kMidiParamsStride = 32;
    inline constexpr std::size_t kMidiSetups = 0x4eb;            // 8 pistes x 36 octets (canal, bank, programme, CC)
    inline constexpr std::size_t kMidiSetupsStride = 36;
    inline constexpr std::size_t kRecorderSetups = 0x60b;        // 8 pistes x 12 octets, avant les scènes
    inline constexpr std::size_t kRecorderStride = 12;
    inline constexpr std::size_t kPartScenes = 1643;             // 16 scènes x 8 pistes x 32 octets
    inline constexpr std::size_t kLfoDesigns = 5899;             // 8 pistes audio x 16 octets signés
    inline constexpr std::size_t kMidiArpMasks = 6187;           // 8 pistes MIDI x 2 octets
    inline constexpr std::size_t kMidiArpOffsets = 6203;         // 8 pistes MIDI x 16 octets signés

    // Codes des machines et des effets.
    inline constexpr std::uint8_t kStaticCode = 0, kFlexCode = 1, kThruCode = 2, kNeighborCode = 3, kPickupCode = 4;
    inline constexpr std::uint8_t kNoFxType = 0, kSpatialType = 5, kDelayType = 8, kEqType = 12, kDjEqType = 13,
                                  kPhaserType = 16, kFlangerType = 17, kChorusType = 18, kCombType = 19,
                                  kCompType = 24, kLofiType = 28; // 4 et 20..22 : ImportTone.h
    inline constexpr std::uint8_t kDefaultLevel = 108;

    // Page SETUP du delay : X, TAPE, DIR, SYNC, LOCK, PASS.
    inline constexpr int kDelayPing = 0, kDelayDir = 2, kDelaySync = 3, kDelayLock = 4;

    // ---- markers ---------------------------------------------------------------------------------
    inline constexpr std::size_t kMarkerBytes = 784;   // un slot : trim, boucle, 64 slices, nombre
    inline constexpr std::size_t kMarkerEntries = 264; // 136 Flex (dont 8 enregistreurs) + 128 Static
    inline constexpr std::size_t kFlexMarkerEntries = kMarkerEntries - static_cast<std::size_t> (kSetSlots);
    inline constexpr std::size_t kMarkersBytes = kHeaderBytes + kMarkerEntries * kMarkerBytes + kChecksumBytes;

    // ---- arr -------------------------------------------------------------------------------------
    inline constexpr std::size_t kArrangementBytes = 11336;
    inline constexpr int kArrangements = 8;

    static_assert (kSettingsOffset == 36576);
    static_assert (kMidiSetups == kMidiParams + kSetTracks * kMidiParamsStride);
    static_assert (kRecorderSetups == kMidiSetups + kSetTracks * kMidiSetupsStride);
    static_assert (kRecorderSetups + kSetTracks * kRecorderStride == kPartScenes);
    static_assert (kMidiArpOffsets + kSetTracks * 16 == kSetPartBytes);
}
