#pragma once

#include "Part.h"
#include "SampleSetup.h"
#include "../Constants.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

// Presets et kits. Un preset est le son d'une piste (machine, sample, réglages), sans les trigs ;
// un kit est le son des kNumTracks pistes et les scènes, c'est-à-dire une Part. Ils sont rangés dans
// la bibliothèque sur le disque (session::PresetLibrary) ; la réserve (pool) est celle du projet.
namespace decatrack::model
{
    // Étiquettes, un bit chacune dans cet ordre (écrit dans les fichiers : ne pas renuméroter).
    inline constexpr const char* kPresetTagNames[] = {
        "KICK", "SNARE", "HAT", "PERC", "BASS", "LEAD", "PAD", "CHORD", "VOX", "LOOP",
        "BREAK", "FX", "DARK", "BRIGHT", "HARD", "SOFT", "SHORT", "LONG", "INPUT", "MIDI"
    };

    inline constexpr int kNumPresetTags = 20;
    static_assert (sizeof (kPresetTagNames) / sizeof (kPresetTagNames[0]) == kNumPresetTags);

    inline constexpr std::uint32_t kPresetTagMask = (std::uint32_t { 1 } << kNumPresetTags) - 1;
    inline constexpr std::uint32_t kMidiPresetTag = std::uint32_t { 1 } << 19; // mis d'office aux presets MIDI
    inline constexpr int kMaxPresetNameLength = 24;
    inline constexpr int kMaxPoolPresets = 128;

    // Machines qui jouent le fichier d'un slot.
    constexpr bool usesSampleFile (MachineType machine) noexcept
    {
        return machine == MachineType::Flex || machine == MachineType::Static;
    }

    // Le sample d'un son rangé hors d'un projet : son fichier (UTF-8) et ses réglages de slot.
    struct PresetSample
    {
        std::string file; // vide : aucun
        SampleSetup setup;

        bool operator== (const PresetSample&) const = default;
    };

    // sound.sampleSlot vaut -1 : le sample est dans « sample ». Seule exception, un slot de recorder
    // (sans fichier), gardé tel quel.
    struct Preset
    {
        std::string name;
        std::uint32_t tags = 0;
        bool locked = false; // protégé en écriture (bibliothèque seulement)
        TrackSound sound;
        PresetSample sample;

        bool operator== (const Preset&) const = default;
    };

    struct Kit
    {
        std::string name;
        bool locked = false;
        Part part; // sampleSlot des pistes : comme dans Preset
        std::array<PresetSample, kNumTracks> samples {};

        bool operator== (const Kit&) const = default;
    };

    using PresetPool = std::vector<Preset>;
}
