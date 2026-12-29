#pragma once

#include "CopyOnWrite.h"
#include "MixSettings.h"
#include "Part.h"
#include "Pattern.h"
#include "Preset.h"
#include "SampleList.h"
#include "Selection.h"

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace decatrack::model
{
    // Modèle de données unique de DecaTrack :
    //   Project -> Banks -> Patterns / Parts -> pistes -> pas -> p-locks.
    //
    // Type valeur : copier un Project donne un état indépendant. Patterns et parts sont partagés
    // en copy-on-write (Cow), donc la copie est peu coûteuse. Un Project est modifié sur le thread
    // message (via ProjectHistory pour l'undo), puis publié tel quel vers l'audio par
    // rt::SnapshotExchange<Project>. L'audio le lit en const, sans le copier ni le détruire.

    inline constexpr int kMasterTrack = kNumTracks - 1; // piste du mix quand masterTrack est actif

    // Mode « Octatrack behaviour » : la première moitié des pistes est audio, la seconde MIDI, et la
    // dernière piste audio est la piste master.
    inline constexpr int kOctaAudioTracks = kNumTracks / 2;
    inline constexpr int kOctaMasterTrack = kOctaAudioTracks - 1;

    constexpr bool isOctaMidiTrack (int track) noexcept { return track >= kOctaAudioTracks && track < kNumTracks; }

    // Machine qu'une piste peut choisir : sans le mode, toutes ; avec, MIDI sur les pistes MIDI
    // seulement, et les machines audio sur les pistes audio seulement.
    constexpr bool machineAllowed (bool octa, int track, MachineType machine) noexcept
    {
        return ! octa || isMidiMachine (machine) == isOctaMidiTrack (track);
    }

    inline constexpr double kMinTempo = 20.0;
    inline constexpr double kMaxTempo = 300.0;
    inline constexpr double kDefaultTempo = 120.0;

    // Réglages d'une piste valables pour tout le projet.
    struct TrackConfig
    {
        int midiChannel = 1; // 1..kNumMidiChannels, canal de sortie MIDI des trigs de la piste
        TrackMix mix;        // tranche de mixeur (module 1.4)
        // MIDI IN : la piste joue les notes reçues sur midiChannel, ses trigs Sample sont ignorés.
        bool midiInput = false;

        bool operator== (const TrackConfig&) const = default;
    };

    struct Bank
    {
        std::array<Cow<Pattern>, kPatternsPerBank> patterns {};
        std::array<Cow<Part>, kPartsPerBank> parts {};
        std::array<std::optional<Cow<Part>>, kPartsPerBank> savedParts {}; // SAVE Part (module 2.12)

        bool operator== (const Bank&) const = default;
    };

    struct Project
    {
        Project();

        std::string name;
        double tempo = kDefaultTempo;
        // Piste master : la dernière piste (kMasterTrack) ne joue pas de sample, elle traite le mix
        // principal par son filtre, son EQ, ses effets et sa tranche.
        bool masterTrack = false;
        // « Octatrack behaviour » (model/OctaMode.h) : la piste master est alors kOctaMasterTrack,
        // quel que soit masterTrack. Se change par setOctaMode, qui règle aussi les pistes vierges.
        bool octatrack = false;
        // En mode : la piste master (masterTrack) est passée de la dernière piste à kOctaMasterTrack ; la
        // désactivation l'y ramène. Écrit avec le mode, dans le même chunk.
        bool octaMasterFromLast = false;
        bool patternTempo = false; // chaque pattern a son tempo (hors DAW, ou Sync désactivé)
        // Dans un DAW : true, le plugin suit le tempo et la position de l'hôte ; false, il joue au tempo
        // du projet ou du pattern, l'hôte ne faisant que le lancer et l'arrêter. Sans effet en standalone.
        bool tempoSync = true;
        float masterLevelDb = 0.0f; // niveau du mix principal (bus 0), kMixLevelMinDb..kMixLevelMaxDb
        // Sortie Cue (bus kCueOutputBus) : niveau du bus et prise des pistes en CUE (avant fader :
        // mute, solo, niveau et balance ignorés, comme une écoute PFL ; ou après fader).
        float cueLevelDb = 0.0f;
        bool cuePostFader = false;
        // Entrées (2026-12-19), paires A B (0) et C D (1) : volume avant tout usage (Thru, recorders,
        // Pickup, écoute directe), 0..1 comme model::inputGainFromUnit (0,5 = 0 dB, 1 = +12 dB) ; écoute
        // directe vers le mix principal, 0..1 (0 : rien, 1 : niveau de l'entrée), avant le master.
        std::array<float, kNumInputPairs> inputGain { 0.5f, 0.5f };
        std::array<float, kNumInputPairs> inputDirect { 0.0f, 0.0f };
        std::array<TrackConfig, kNumTracks> tracks {};
        std::array<Bank, kNumBanks> banks {};
        Cow<SampleList> samples;    // fichiers des slots Flex et Static (module 1.5)
        std::vector<std::string> sampleFolders; // dossiers (UTF-8) où chercher les samples introuvables
        Cow<PresetPool> pool;       // réserve de presets du projet (au plus kMaxPoolPresets)
        PatternSelection selection; // pattern joué et chaîne (module 2.8), forme canonique

        // Réglages de jeu du crossfader (module 2.7), hors de l'undo : position (0 = A, 1 = B) et
        // côtés coupés. Dans le moteur, la position vient de SamplerProcessor::setCrossfader.
        float crossfader = 0.0f;
        std::array<bool, kNumSceneSides> sceneMute {};

        // Lecture (tous threads, sur un Project publié).
        const Pattern& pattern (int bank, int patternIndex) const;
        bool hasMaster() const noexcept { return masterTrack || octatrack; }
        int masterTrackIndex() const noexcept { return octatrack ? kOctaMasterTrack : kMasterTrack; }
        bool isMaster (int track) const noexcept { return hasMaster() && track == masterTrackIndex(); }
        bool allowsMachine (int track, MachineType machine) const noexcept { return machineAllowed (octatrack, track, machine); }
        double tempoOf (int patternId) const noexcept; // tempo joué par ce pattern (identifiant global)
        const Part& part (int bank, int partIndex) const;
        const Part& partForPattern (int bank, int patternIndex) const;
        int trackMidiChannel (int track) const;
        bool trackMidiInput (int track) const;
        const TrackMix& trackMix (int track) const;
        const std::string& flexSample (int slot) const;   // vide : slot libre (slot valide supposé)
        const std::string& staticSample (int slot) const;

        // Réglages du sample d'un slot (module 2.3). Machine sans sample ou slot invalide : réglages
        // par défaut.
        const SampleSetup& sampleSetup (MachineType machine, int slot) const noexcept;

        // Écriture (thread message seulement). Copie le pattern / la part s'il est partagé.
        Pattern& editPattern (int bank, int patternIndex);
        Part& editPart (int bank, int partIndex);

        void setTempo (double bpm) noexcept;
        void setSelection (const PatternSelection& newSelection);      // normalisée
        void setCrossfader (float position) noexcept;                  // borné à 0..1, NaN : 0
        void setTrackMidiChannel (int track, int channel) noexcept; // borné à 1..kNumMidiChannels
        void setTrackMidiInput (int track, bool enabled) noexcept;
        void setTrackMix (int track, const TrackMix& mix) noexcept;    // niveau et balance bornés
        void setMasterLevel (float db) noexcept;                       // borné, NaN : silence
        void setCueLevel (float db) noexcept;                          // idem, pour le bus Cue
        void setInputGain (int pair, float unit) noexcept;             // borné à 0..1, NaN : défaut
        void setInputDirect (int pair, float unit) noexcept;           // idem
        void setFlexSample (int slot, std::string file);               // slot invalide : ignoré ; autre fichier : réglages remis à zéro
        void setStaticSample (int slot, std::string file);              // autre fichier : réglages remis à zéro
        void setSampleSetup (MachineType machine, int slot, const SampleSetup& setup); // normalisé ; slot invalide : ignoré

        bool operator== (const Project&) const = default;
    };

    // Vrai pour des index valides (les accesseurs ci-dessus les supposent valides).
    constexpr bool isValidBank (int bank) noexcept { return bank >= 0 && bank < kNumBanks; }
    constexpr bool isValidPatternIndex (int p) noexcept { return p >= 0 && p < kPatternsPerBank; }
    constexpr bool isValidPartIndex (int p) noexcept { return p >= 0 && p < kPartsPerBank; }
    constexpr bool isValidTrack (int t) noexcept { return t >= 0 && t < kNumTracks; }
    constexpr bool isValidStep (int s) noexcept { return s >= 0 && s < kMaxSteps; }
}
