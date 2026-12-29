#pragma once

// Interne à l'export : ce que partagent SetExport.cpp et les Export*.cpp.

#include "SetLayout.h"

#include <decatrack/core/external/SetExport.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace decatrack::external
{
    using model::ParamId;
    using Bytes = std::vector<std::uint8_t>;
    using LockBlock = std::array<std::uint8_t, kLockBytes>;

    // ---- ExportTemplates.cpp : les fichiers d'un projet neuf de la machine (OS 1.30D, ou 1.40) ----
    Bytes blankBank (bool os140); // somme de contrôle à poser après les modifications
    Bytes blankMarkers();
    Bytes blankArrangement();     // somme comprise
    void writeChecksum (Bytes& file) noexcept;

    // Réglages d'origine d'un effet : page principale et page SETUP (6 octets chacune).
    struct FxBytes { std::array<std::uint8_t, 6> main, setup; };
    FxBytes fxDefaults (std::uint8_t code) noexcept;

    // ---- ExportSamples.cpp : réservoir AUDIO, .ot et markers -------------------------------------
    struct ExportedSample
    {
        bool isStatic = false;
        int slot = 0;          // 0..127
        std::string name;      // nom dans AUDIO, Latin-1
        std::int64_t frames = 0;
        double seconds = 0.0;
        bool present = false;  // fichier écrit dans AUDIO
    };

    struct SamplePool
    {
        std::vector<ExportedSample> samples; // Flex puis Static, dans l'ordre des slots

        // Slot sans fichier de la liste, pour une piste sans sample (le dernier libre).
        int emptySlot (bool isStatic) const noexcept;
    };

    // false : abandon demandé. step : appelé avant chaque sample.
    bool writeAudioPool (const model::Project& project, const std::filesystem::path& folder, SamplePool& pool,
                         SetExportReport& report, const std::function<bool()>& step);

    Bytes markersFile (const model::Project& project, const SamplePool& pool);

    // ---- ExportProject.cpp ------------------------------------------------------------------------
    Bytes projectFile (const model::Project& project, const SamplePool& pool, bool os140);

    // ---- ExportPlan.cpp : ce que devient une piste audio d'une part ------------------------------
    enum class FxSource { Filler, Filter, Eq, Fx1, Fx2 };

    struct FxPlace
    {
        std::uint8_t code = kNoFxType;
        FxSource source = FxSource::Filler;
    };

    struct TrackPlan
    {
        bool untouched = false;    // rien de réglé ni joué : la piste neuve de la machine
        bool slice = false;        // SLIC : STRT choisit une slice
        bool linearLength = false; // LEN = TIME
        bool autoLoop = false;     // LOOP = AUTO (boucle par slice)
        std::array<FxPlace, 2> fx {};  // effets 1 et 2 de la machine
        std::array<int, 2> eqBands { -1, -1 }; // bandes de l'EQ DecaTrack sur les bandes 1 et 2
        bool reverbSend = false;   // MIXF : MIX est un envoi
        std::uint8_t delayDir = 127;
        bool repeater = false;     // delay en répéteur (LOCK) : muet tant que FREEZE ne le gèle pas
        std::array<int, model::kNumLfos> lfoTarget { -1, -1, -1 }; // PMTR (-1 : aucun)
        float overflowDb = 0.0f;   // volume au-delà du LEVEL de la machine, reporté sur VOL
        float balance = 0.0f;      // balance de la tranche, ajoutée à BAL
        double bpm = 120.0;

        // Effet de la machine (0 ou 1) qui porte la source ; -1 : aucun.
        int slotOf (FxSource source) const noexcept
        {
            return fx[0].source == source ? 0 : (fx[1].source == source ? 1 : -1);
        }
    };

    TrackPlan planTrack (const model::Project& project, int bank, int part, const model::Part& sound, int track,
                         SetExportReport& report);

    // ---- ExportLocks.cpp --------------------------------------------------------------------------
    // Réglages d'une piste audio dans les 32 octets « lecture, LFO, AMP, effet 1, effet 2 ».
    // step == nullptr : les réglages de la part (block déjà rempli des valeurs d'origine) ; sinon les
    // seuls verrous du pas (block rempli de 0xFF). Rend le nombre de verrous non écrits.
    int encodeTrack (const TrackPlan& plan, const model::Project& project, const model::TrackSound& sound,
                     const model::Step* step, LockBlock& block, SetExportReport& report);

    // Réglages NOTE, ARP, CTRL d'une piste MIDI ; même convention.
    int encodeMidi (const model::TrackSound& sound, const model::Step* step, LockBlock& block);

    // ---- parts : ExportMidi.cpp, ExportPartExtras.cpp --------------------------------------------
    // Réglages de la piste MIDI m d'une part (subBank : format 1.40).
    void writeMidiPart (const model::Project& project, const model::Part& part, int m, bool subBank, std::uint8_t* out,
                        SetExportReport& report);
    // Scènes d'une part ; plans : ceux de ses 8 pistes audio.
    void writeScenes (const model::Project& project, const model::Part& part, const TrackPlan* plans, std::uint8_t* out,
                      SetExportReport& report);
    void writeRecorder (const model::Bank& bank, int partIndex, int t, const model::TrackSound& sound, std::uint8_t* out,
                        SetExportReport& report);

    // ---- ExportParts.cpp et ExportPatterns.cpp ----------------------------------------------------
    // Écrit dans le bank les parts (en cours et sauvegardées) et les patterns de la bank b.
    void writeParts (const model::Project& project, int b, const SamplePool& pool, std::uint8_t* bankData,
                     std::size_t partsOffset, std::vector<TrackPlan>& plans, SetExportReport& report);
    void writePatterns (const model::Project& project, int b, const std::vector<TrackPlan>& plans,
                        std::uint8_t* bankData, std::size_t patternBytes, SetExportReport& report);

    // Plan de la piste audio t de la part p (plans : 4 parts x 8 pistes).
    inline const TrackPlan& planOf (const std::vector<TrackPlan>& plans, int p, int t) noexcept
    {
        return plans[static_cast<std::size_t> (p * kSetTracks + t)];
    }
}
