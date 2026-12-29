#pragma once

#include "HardwareGeometry.h"

#include <decatrack/core/model/Part.h>

// Positions de ce que le mode « Octatrack behaviour » ajoute à la façade (mêmes coordonnées que
// HardwareGeometry.h) : voyant, liste des pistes non conformes, choix de la machine.
namespace decatrack::ui::hw
{
    inline constexpr int kOctaRows = 7, kMachineBoxes = model::kNumMachineTypes;
    inline constexpr float kOctaPanelTop = 176.0f; // liste et choix : sous la bande des pistes

    inline const Rect kOctaBadge { 22.0f, 400.0f, 124.0f, 60.0f };
    inline const Rect kOctaGoTo { 812.0f, 366.0f, 150.0f, 22.0f };
    inline const Rect kOctaDone { 974.0f, 366.0f, 94.0f, 22.0f };

    inline Rect octaRow (int row) noexcept { return { kGraph.getX(), 226.0f + 20.0f * (float) row, 576.0f, 20.0f }; }

    inline Rect machineBox (int index) noexcept
    {
        constexpr float kGap = 14.0f;
        const float width = (kGraph.getWidth() - kGap * (float) (kMachineBoxes - 1)) / (float) kMachineBoxes;
        return { kGraph.getX() + (width + kGap) * (float) index, 222.0f, width, 52.0f };
    }
}
