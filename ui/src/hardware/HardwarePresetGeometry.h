#pragma once

#include "HardwareGeometry.h"
#include "PresetBrowser.h"

#include <decatrack/core/model/Preset.h>

#include <cstring>

// Positions du navigateur de presets et de kits, dans le grand cadre de l'écran (repère de la façade) :
// les mêmes pour le dessin (HardwarePresets.cpp) et la souris (HardwarePresetInput.cpp).
namespace decatrack::ui::hw::preset
{
    inline Rect bankTab (int bank) noexcept { return { 194.0f + 46.4f * (float) bank, 137.0f, 40.0f, 18.0f }; }
    inline Rect row (int line) noexcept { return { 188.0f, 159.0f + 21.0f * (float) line, 866.0f, 20.0f }; }

    // Aide cliquable en bas : Entrée, pads, tri, opérations, Échap.
    inline Rect footer (int index) noexcept
    {
        constexpr float kX[] = { 194.0f, 324.0f, 440.0f, 534.0f, 676.0f, 786.0f };
        return { kX[index], 371.0f, kX[index + 1] - kX[index] - 6.0f, 16.0f };
    }

    inline const Rect kSortPanel { 181.0f, 114.0f, 240.0f, 272.0f };
    inline const Rect kOpsPanel { 822.0f, 114.0f, 240.0f, 272.0f };

    inline Rect panel (PresetBrowser::Panel which) noexcept
    {
        return which == PresetBrowser::Panel::Sort || which == PresetBrowser::Panel::Bank ? kSortPanel : kOpsPanel;
    }

    inline Rect item (Rect box, int index) noexcept
    {
        return { box.getX() + 7.0f, box.getY() + 30.0f + 23.5f * (float) index, box.getWidth() - 14.0f, 22.0f };
    }

    // Fenêtre du nom et des étiquettes, et fenêtre de confirmation.
    inline const Rect kDialog { 278.0f, 126.0f, 688.0f, 250.0f };
    inline const Rect kNameField { 298.0f, 153.0f, 648.0f, 32.0f };
    inline const Rect kSearchField { 570.0f, 136.0f, 300.0f, 20.0f };
    inline const Rect kDialogOk { 763.0f, 339.0f, 86.0f, 28.0f };
    inline const Rect kDialogCancel { 860.0f, 339.0f, 86.0f, 28.0f };
    inline const Rect kConfirm { 370.0f, 186.0f, 500.0f, 130.0f };
    inline const Rect kConfirmYes { 526.0f, 270.0f, 86.0f, 28.0f };
    inline const Rect kConfirmNo { 628.0f, 270.0f, 86.0f, 28.0f };

    // Étiquette n, à la suite des précédentes, ligne après ligne.
    inline Rect chip (int tag) noexcept
    {
        float x = kNameField.getX(), y = 213.0f;

        for (int i = 0;; ++i)
        {
            const float width = 22.0f + 9.4f * (float) std::strlen (model::kPresetTagNames[i]);

            if (x + width > kNameField.getRight())
            {
                x = kNameField.getX();
                y += 28.0f;
            }

            if (i == tag)
                return { x, y, width, 22.0f };

            x += width + 8.0f;
        }
    }
}
