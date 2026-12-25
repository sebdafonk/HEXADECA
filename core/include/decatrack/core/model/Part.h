#pragma once

#include "Params.h"
#include "Scene.h"
#include "../Constants.h"

#include <array>
#include <cstdint>

namespace decatrack::model
{
    // Type de machine d'une piste. Valeurs écrites dans les fichiers : ne pas renuméroter.
    enum class MachineType : std::uint8_t
    {
        Flex = 0,     // sample en RAM
        Static = 1,   // sample lu en streaming disque
        Thru = 2,     // entrée audio (module 2.10)
        Neighbor = 3, // sortie de la piste précédente (module 2.10)
        Pickup = 4,   // looper (module 2.10)
        Midi = 5,     // machine MIDI : pas de son, notes, accords, arpegiateur et CC envoyes en MIDI
    };

    inline constexpr int kNumMachineTypes = 6;

    constexpr bool isMidiMachine (MachineType machine) noexcept { return machine == MachineType::Midi; }

    // Machine sans sample (module 2.10) : la piste traite un signal en continu au lieu de jouer
    // des notes (Thru : entrée ; Neighbor : piste précédente ; Pickup : looper).
    constexpr bool isLiveMachine (MachineType machine) noexcept
    {
        return machine == MachineType::Thru || machine == MachineType::Neighbor || machine == MachineType::Pickup;
    }

    // Son d'une piste dans une part : machine, sample et valeurs de base des paramètres
    // (les p-locks des pas les remplacent pas à pas).
    struct TrackSound
    {
        MachineType machine = MachineType::Flex;
        int sampleSlot = -1; // -1 : aucun sample
        std::array<float, kNumTrackParams> params = defaultParams();

        float param (ParamId id) const noexcept { return params[static_cast<std::size_t> (paramIndex (id))]; }
        void setParam (ParamId id, float value) noexcept { params[static_cast<std::size_t> (paramIndex (id))] = clampParam (id, value); }

        static constexpr std::array<float, kNumTrackParams> defaultParams() noexcept
        {
            std::array<float, kNumTrackParams> values {};

            for (int i = 0; i < kNumTrackParams; ++i)
                values[static_cast<std::size_t> (i)] = kParamInfos[i].defaultValue;

            return values;
        }

        bool operator== (const TrackSound&) const = default;
    };

    // Une part : le son des kNumTracks pistes, et (module 2.7) ses kNumScenes scènes avec celles
    // posées sur les côtés A et B du crossfader. Plusieurs patterns d'une bank partagent une part.
    struct Part
    {
        std::array<TrackSound, kNumTracks> tracks {};
        std::array<Scene, kNumScenes> scenes {};
        std::array<int, kNumSceneSides> sideScene = kDefaultSideScene; // scène de A, puis de B

        // Scène posée sur un côté (côté valide).
        const Scene& sceneOn (int side) const noexcept
        {
            return scenes[static_cast<std::size_t> (sideScene[static_cast<std::size_t> (side)])];
        }

        Scene& scene (int index) { return scenes[static_cast<std::size_t> (index)]; }
        const Scene& scene (int index) const { return scenes[static_cast<std::size_t> (index)]; }

        TrackSound& track (int index) { return tracks[static_cast<std::size_t> (index)]; }
        const TrackSound& track (int index) const { return tracks[static_cast<std::size_t> (index)]; }

        bool operator== (const Part&) const = default;
    };
}
