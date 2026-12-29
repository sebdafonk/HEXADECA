#pragma once

#include <decatrack/core/serial/ByteStream.h>

// Tags des chunks du format projet (détail interne de ProjectWriter.cpp / ProjectReader.cpp).
// Une fois publié, un tag ne change plus de sens : un nouveau champ prend un nouveau tag.
//
// DTPJ | u32 version
//   NAME  string                       nom du projet
//   TMPO  f64                          tempo (BPM)
//   MSTR  f32                          niveau master en dB (absent : 0 dB)
//   SMPL  u8 liste, u16 slot, string   fichier d'un slot (liste 0 = Flex, 1 = Static ; UTF-8),
//                                      un chunk par slot occupé (module 1.5)
//   SSET  u8 liste, u16 slot, u8 slices, f32 bpm   réglages du sample d'un slot, après son SMPL,
//                                      seulement hors défaut (module 2.3 ; absent : ni slices ni BPM)
//   TRCK  u8 piste, puis :             réglages de piste
//     MIDI  u8                         canal MIDI 1..16
//     MINP  u8                         1 : la piste joue les notes reçues (absent : 0)
//     MLVL  f32                        niveau de la tranche en dB (absent : 0 dB)
//     MBAL  f32                        balance -1..+1 (absent : 0)
//     MUTE  u8                         1 : piste coupée (absent : 0)
//     SOLO  u8                         1 : piste en solo (absent : 0)
//     ROUT  u8                         TrackRouting (absent : Auto)
//     MTAP  u8                         SeparateTap (absent : après fader)
//     MCUE  u8                         1 : piste envoyée à la sortie Cue (absent : 0)
//   CUEL  f32                          niveau du bus Cue en dB (absent : 0 dB)
//   CUEP  u8                           1 : Cue après fader (absent : avant fader)
//   INGN  f32 x 2                      volume des entrées A B et C D, 0..1 (absent : 0,5 = 0 dB)
//   INDR  f32 x 2                      écoute directe des entrées A B et C D, 0..1 (absent : 0)
//   SELP  u16                          pattern choisi, identifiant global (absent : A01 ; module 2.8)
//   CHAN  u16 x n                      chaîne de patterns, identifiants globaux (absent : aucune)
//   POOL  PRST string x n              réserve de presets, un preset encodé (PresetFormat.h) par chunk
//   PREL  u16 rang, string             chemin relatif du sample d'un preset de la réserve (comme SREL)
//   BANK  u8 bank, puis :
//     PATN  u8 pattern, puis :
//       PLEN  u8                       longueur 1..kMaxSteps
//       PPRT  u8                       part utilisée
//       PSCL  u8                       PatternScale (absent : échelle 1)
//       PSWG  u8                       swing en % (absent : 50)
//       PINF  u8                       1 : longueur maîtresse infinie (absent : 0)
//       PCHA  u16                      chaînage après N pas (absent : 0 = fin du pattern)
//       PTRK  u8 piste, puis :
//         TLEN  u8                     longueur propre de la piste (absent : suit le pattern)
//         TSCL  u8                     vitesse propre de la piste, un PatternScale (absent : celle du pattern)
//         STEP  u8 pas, puis :
//           TRIG  u8                   TrigType
//           RTRG                           trig d'enregistrement (absent : aucun ; module 2.9)
//           ONCE  u8                       one-shot : bit 0 trig de lecture, bit 1 d'enregistrement (2d)
//           LOCK  u16 ParamId, f32     un chunk par p-lock
//           COND  u8 type, u8 a, u8 b      TrigCondition (absent : aucune ; module 2.2)
//           UTIM  i32                      micro-timing en 1/24 de pas (absent : 0 ; module 2.2)
//     PART  u8 part, puis :
//       TSND  u8 piste, puis :
//         MACH  u8                     MachineType
//         SLOT  i32                    slot de sample (-1 : aucun)
//         PARM  u16 ParamId, f32       un chunk par paramètre
//       SCSL  u8 scène de A, u8 scène de B   seulement hors défaut (1 et 9 ; module 2.7)
//       SCLK  u8 scène, u8 piste, u16 ParamId, f32   un chunk par lock de scène (module 2.7)
//   XFAD  f32                          position du crossfader 0..1 (absent : 0 ; module 2.7)
//   XMUT  u8                           bit 0 : côté A coupé, bit 1 : B (absent : aucun ; module 2.7)
//     SPRT  u8 part, puis des TSND     copie mémorisée d'une part (SAVE Part ; module 2.12)
//   SREL  u8 liste, u16 slot, string   fichiers de projet et état hôte seulement (ProjectFile.cpp) :
//                                      chemin relatif au dossier du projet (module 2.12)
//   PFIL  u8 drapeaux, string          état hôte seulement : fichier du projet (module 2.12) ;
//                                      drapeau 1 : modifications non enregistrées
namespace decatrack::model::format
{
    using serial::makeTag;

    inline constexpr std::uint32_t kMagic = makeTag ('D', 'T', 'P', 'J');

    inline constexpr std::uint32_t kSlicePoints = makeTag ('S', 'L', 'C', 'P'); // slices libres d'un slot, après SSET
    inline constexpr std::uint32_t kTransientDb = makeTag ('S', 'T', 'R', 'S'); // seuil TRES d'un slot, après SSET, avant SLCP
    inline constexpr std::uint32_t kSampleAttributes = makeTag ('S', 'A', 'T', 'R'); // attributs d'un slot, après SSET, STRS et SLCP
    inline constexpr std::uint32_t kName = makeTag ('N', 'A', 'M', 'E');
    inline constexpr std::uint32_t kSampleFolder = makeTag ('S', 'D', 'I', 'R'); // chaîne, un chunk par dossier
    inline constexpr std::uint32_t kSelectedPattern = makeTag ('S', 'E', 'L', 'P');
    inline constexpr std::uint32_t kChain = makeTag ('C', 'H', 'A', 'N');
    inline constexpr std::uint32_t kTempo = makeTag ('T', 'M', 'P', 'O');
    inline constexpr std::uint32_t kTempoMode = makeTag ('T', 'M', 'O', 'D');    // u8 1 : un tempo par pattern
    inline constexpr std::uint32_t kPatternTempo = makeTag ('P', 'T', 'M', 'P'); // f64, dans un pattern
    inline constexpr std::uint32_t kTempoSync = makeTag ('T', 'S', 'Y', 'N');    // u8 0 : tempo interne dans un DAW
    inline constexpr std::uint32_t kTrack = makeTag ('T', 'R', 'C', 'K');
    inline constexpr std::uint32_t kMidiChannel = makeTag ('M', 'I', 'D', 'I');
    inline constexpr std::uint32_t kMidiInput = makeTag ('M', 'I', 'N', 'P');
    inline constexpr std::uint32_t kMasterLevel = makeTag ('M', 'S', 'T', 'R');
    inline constexpr std::uint32_t kSampleFile = makeTag ('S', 'M', 'P', 'L');
    inline constexpr std::uint32_t kSampleSetup = makeTag ('S', 'S', 'E', 'T');
    inline constexpr std::uint32_t kMixLevel = makeTag ('M', 'L', 'V', 'L');
    inline constexpr std::uint32_t kMixBalance = makeTag ('M', 'B', 'A', 'L');
    inline constexpr std::uint32_t kMixMute = makeTag ('M', 'U', 'T', 'E');
    inline constexpr std::uint32_t kMixSolo = makeTag ('S', 'O', 'L', 'O');
    inline constexpr std::uint32_t kMixRouting = makeTag ('R', 'O', 'U', 'T');
    inline constexpr std::uint32_t kMixTap = makeTag ('M', 'T', 'A', 'P');
    inline constexpr std::uint32_t kMixCue = makeTag ('M', 'C', 'U', 'E');     // u8 1, dans TRCK : piste envoyée au Cue
    inline constexpr std::uint32_t kCueLevel = makeTag ('C', 'U', 'E', 'L');   // f32, niveau du bus Cue
    inline constexpr std::uint32_t kCuePost = makeTag ('C', 'U', 'E', 'P');    // u8 1 : Cue après fader
    inline constexpr std::uint32_t kInputGain = makeTag ('I', 'N', 'G', 'N');  // f32 x 2 : volume des paires A B, C D
    inline constexpr std::uint32_t kInputDirect = makeTag ('I', 'N', 'D', 'R'); // f32 x 2 : écoute directe A B, C D
    inline constexpr std::uint32_t kBank = makeTag ('B', 'A', 'N', 'K');
    inline constexpr std::uint32_t kPattern = makeTag ('P', 'A', 'T', 'N');
    inline constexpr std::uint32_t kPatternLength = makeTag ('P', 'L', 'E', 'N');
    inline constexpr std::uint32_t kPatternPart = makeTag ('P', 'P', 'R', 'T');
    inline constexpr std::uint32_t kPatternScale = makeTag ('P', 'S', 'C', 'L');
    inline constexpr std::uint32_t kPatternSwing = makeTag ('P', 'S', 'W', 'G');
    inline constexpr std::uint32_t kPatternTrack = makeTag ('P', 'T', 'R', 'K');
    inline constexpr std::uint32_t kTrackScale = makeTag ('T', 'S', 'C', 'L'); // u8, dans PTRK : vitesse propre de la piste
    inline constexpr std::uint32_t kPatternInfinite = makeTag ('P', 'I', 'N', 'F'); // u8 1 : longueur maîtresse infinie
    inline constexpr std::uint32_t kPatternChainAfter = makeTag ('P', 'C', 'H', 'A'); // u16 : chaînage après N pas
    inline constexpr std::uint32_t kTrackLength = makeTag ('T', 'L', 'E', 'N');
    inline constexpr std::uint32_t kTrackSwing = makeTag ('T', 'S', 'W', 'G'); // écrit si la piste a son swing
    inline constexpr std::uint32_t kStep = makeTag ('S', 'T', 'E', 'P');
    inline constexpr std::uint32_t kSlideTrig = makeTag ('S', 'L', 'I', 'D'); // dans STEP, sans contenu
    inline constexpr std::uint32_t kTrig = makeTag ('T', 'R', 'I', 'G');
    inline constexpr std::uint32_t kLock = makeTag ('L', 'O', 'C', 'K');
    inline constexpr std::uint32_t kCondition = makeTag ('C', 'O', 'N', 'D');
    inline constexpr std::uint32_t kMicroTiming = makeTag ('U', 'T', 'I', 'M');
    inline constexpr std::uint32_t kRecordTrig = makeTag ('R', 'T', 'R', 'G');
    inline constexpr std::uint32_t kOneShot = makeTag ('O', 'N', 'C', 'E');    // u8 bits, dans STEP
    inline constexpr std::uint32_t kPart = makeTag ('P', 'A', 'R', 'T');
    inline constexpr std::uint32_t kTrackSound = makeTag ('T', 'S', 'N', 'D');
    inline constexpr std::uint32_t kMachine = makeTag ('M', 'A', 'C', 'H');
    inline constexpr std::uint32_t kSampleSlot = makeTag ('S', 'L', 'O', 'T');
    inline constexpr std::uint32_t kParam = makeTag ('P', 'A', 'R', 'M');
    inline constexpr std::uint32_t kSavedPart = makeTag ('S', 'P', 'R', 'T');
    inline constexpr std::uint32_t kSideScenes = makeTag ('S', 'C', 'S', 'L');
    inline constexpr std::uint32_t kSceneLock = makeTag ('S', 'C', 'L', 'K');
    inline constexpr std::uint32_t kCrossfader = makeTag ('X', 'F', 'A', 'D');
    inline constexpr std::uint32_t kSceneMute = makeTag ('X', 'M', 'U', 'T');
    inline constexpr std::uint32_t kMasterTrack = makeTag ('M', 'T', 'R', 'K'); // u8 1 : la dernière piste traite le mix, puis u8 son numéro
    // u8 1 : mode « Octatrack behaviour » [u8 1 : la piste master venait de la dernière piste], écrit
    // avant les banks. Une piste absente d'une part a alors
    // le son par défaut du mode (model::layoutDefaultSound) : MIDI sur T9 à T16.
    inline constexpr std::uint32_t kOctaMode = makeTag ('O', 'C', 'T', 'M');
    inline constexpr std::uint32_t kRelativeSample = makeTag ('S', 'R', 'E', 'L');
    inline constexpr std::uint32_t kProjectLink = makeTag ('P', 'F', 'I', 'L');
    inline constexpr std::uint32_t kPool = makeTag ('P', 'O', 'O', 'L');
    inline constexpr std::uint32_t kPoolPreset = makeTag ('P', 'R', 'S', 'T');
    inline constexpr std::uint32_t kPoolSample = makeTag ('P', 'R', 'E', 'L');
    inline constexpr std::size_t kMaxPoolPresetBytes = 1 << 20;
}

namespace decatrack::model
{
    struct Pattern;
    struct TrackMix;
    struct SampleList;
    struct Project;
    struct Part;

    namespace format
    {
        // Part (PartFormat.cpp) : contenu d'un chunk PART ou SPRT (sons des pistes et scènes).
        // readPart renvoie false si corrompu. Une piste au son par défaut n'est pas écrite (celui du
        // mode « Octatrack behaviour » avec octatrack) ; readPart complète la part qu'on lui donne.
        void writePart (serial::ByteWriter& w, const Part& part, bool octatrack);
        bool readPart (serial::ByteReader& r, Part& part);

        // MasterMigration.cpp : fichiers à 10 pistes, la piste master passe de from à to (vide).
        void moveMasterTrack (Project& project, int from, int to);

        // Pattern (PatternFormat.cpp) : contenu d'un chunk PATN. Renvoie false si corrompu ; les
        // chunks inconnus sont sautés, une condition invalide est ignorée, un micro-timing borné.
        bool readPattern (serial::ByteReader& r, Pattern& pattern);

        // Mixeur (MixFormat.cpp) : chunks écrits seulement hors valeur par défaut.
        void writeTrackMix (serial::ByteWriter& w, const TrackMix& mix);
        void writeMasterLevel (serial::ByteWriter& w, float masterLevelDb);
        void writeCue (serial::ByteWriter& w, float cueLevelDb, bool cuePostFader);
        void writeInputs (serial::ByteWriter& w, const Project& project);
        // Lit INGN ou INDR ; handled : le chunk a été reconnu.
        bool readInputChunk (std::uint32_t tag, serial::ByteReader& body, Project& project, bool& handled);

        // Lit un chunk de tranche s'il en est un (handled = true). Renvoie false si corrompu.
        // Une valeur hors limites est bornée ; un routage ou une prise inconnus sont ignorés.
        bool readTrackMixChunk (std::uint32_t tag, serial::ByteReader& body, TrackMix& mix, bool& handled);

        // Liste des samples (SampleFormat.cpp) : un chunk SMPL par slot occupé.
        inline constexpr std::uint8_t kFlexList = 0;
        inline constexpr std::uint8_t kStaticList = 1;
        inline constexpr std::size_t kMaxSamplePathBytes = 32768;

        void writeSampleList (serial::ByteWriter& w, const SampleList& list); // SMPL (+ SSET hors défaut)

        // Corps d'un chunk SMPL. Liste ou slot inconnus : ignorés. Renvoie false si corrompu.
        bool readSampleFile (serial::ByteReader& body, Project& project);

        // Corps d'un chunk SSET (valeurs normalisées). Liste ou slot inconnus : ignorés.
        bool readSlicePoints (serial::ByteReader& body, Project& project);
        bool readSampleSetup (serial::ByteReader& body, Project& project);
        bool readSampleAttributes (serial::ByteReader& body, Project& project);
        bool readTransientDb (serial::ByteReader& body, Project& project); // STRS
    }
}
