#pragma once

#include "PanelLayout.h"

#include <decatrack/core/Constants.h>

// Positions de la façade matérielle, dans le même repère que la grille (abscisse 0 = bord gauche du
// contenu, voir PanelLayout.h). De haut en bas : barre du haut (logos à gauche, LEVEL et MASTER à droite), écran
// entre les pages de piste et la colonne du pattern, les six encodeurs sous leurs valeurs, le crossfader,
// puis le transport et les pads sur deux rangées de 8, comme les deux rangées du clavier.
namespace decatrack::ui::hw
{
    using Rect = juce::Rectangle<float>;

    inline constexpr float kKeyH = 36.0f, kTopY = 26.0f;

    // Écran central : le cadre, puis ce qu'on y écrit.
    inline const Rect kScreen { 154.0f, 106.0f, 932.0f, 290.0f };
    inline const Rect kMemory { 172.0f, 111.0f, 896.0f, 12.0f };    // RAM des samples et des recorders
    inline const Rect kHeader { 172.0f, 127.0f, 896.0f, 18.0f };
    inline const Rect kStripArea { 172.0f, 148.0f, 896.0f, 21.0f }; // les pistes, leurs vu-mètres dessous
    inline const Rect kGraph { 172.0f, 180.0f, 896.0f, 128.0f };    // forme d'onde, LFO, marches de DESIGN
    inline const Rect kFooter { 172.0f, 359.0f, 896.0f, 18.0f };    // pas sélectionné, sinon le message
    inline const Rect kHelpLine { 172.0f, 379.0f, 896.0f, 14.0f };  // l'aide sous la souris

    // Le grand écran : mixer, slots, éditeur de sample (sur l'écran, les encodeurs et la colonne de droite).
    inline const Rect kDeck { 146.0f, 96.0f, 1126.0f, 408.0f };

    inline Rect stripCell (int t) noexcept
    {
        const float width = (kStripArea.getWidth() + 3.0f) / (float) kNumTracks;
        return { kStripArea.getX() + width * (float) t, kStripArea.getY(), width - 3.0f, kStripArea.getHeight() };
    }

    inline float column() noexcept { return (kGraph.getWidth() + 8.0f) / (float) kNumParams; }

    // Les six réglages de la page (A..F), sur une ligne ; index 6 : SEND ou HCUT, au-dessus de F.
    inline Rect cell (int k) noexcept
    {
        const bool extra = k >= kNumParams;
        const int at = extra ? kNumParams - 1 : k;
        return { kGraph.getX() + column() * (float) at, extra ? 262.0f : 312.0f, column() - 8.0f, 44.0f };
    }

    // Chaque encodeur est sous la case de son réglage.
    inline Rect knob (int k) noexcept
    {
        const float cx = cell (k).getCentreX(), cy = 448.0f;
        return { cx - 26.0f, cy - 26.0f, 52.0f, 52.0f };
    }

    // Pages de la piste, en colonne à gauche de l'écran.
    inline Rect pageKeyRect (int i) noexcept { return { 40.0f, 120.0f + 55.0f * (float) i, 78.0f, 42.0f }; }

    // Pattern, part, preset et recorders, en colonne à droite, alignée sur le bord des pads.
    inline const Rect kBankKey { 1118.0f, 120.0f, 72.0f, 40.0f };
    inline const Rect kPtnKey { 1196.0f, 120.0f, 72.0f, 40.0f };
    inline const Rect kPartKey { 1118.0f, 170.0f, 72.0f, 40.0f };
    inline const Rect kChainKey { 1196.0f, 170.0f, 72.0f, 40.0f };
    inline const Rect kPresetKey { 1118.0f, 244.0f, 150.0f, 40.0f };
    inline Rect recKey (int i) noexcept { return { 1118.0f + 52.0f * (float) i, 342.0f, 46.0f, 40.0f }; }

    // Page de dons, sous les recorders ; le grand écran la couvre.
    inline const Rect kDonate { 1163.0f, 424.0f, 60.0f, 40.0f };

    // Barre du haut.
    inline const Rect kMaster { 1188.0f, 18.0f, 52.0f, 52.0f };
    inline const Rect kMasterMeter { 1262.0f, 14.0f, 8.0f, 60.0f };
    inline const Rect kPattern { 274.0f, 10.0f, 96.0f, 80.0f }; // pattern joué, et le suivant qui clignote
    inline const Rect kProject { 378.0f, 14.0f, 262.0f, 40.0f };
    inline const Rect kTempo { 378.0f, 54.0f, 262.0f, 22.0f };
    inline const Rect kUndo { 654.0f, kTopY, 42.0f, kKeyH };
    inline const Rect kRedo { 704.0f, kTopY, 42.0f, kKeyH };
    inline const Rect kMidiKey { 754.0f, kTopY, 48.0f, kKeyH };
    inline const Rect kMix { 810.0f, kTopY, 48.0f, kKeyH };
    inline const Rect kSkin { 866.0f, kTopY, 48.0f, kKeyH };
    inline const Rect kSave { 942.0f, kTopY, 50.0f, kKeyH };
    inline const Rect kReload { 998.0f, kTopY, 62.0f, kKeyH };
    inline const Rect kLevel { 1095.0f, 19.0f, 52.0f, 52.0f }; // niveau de la piste choisie
    inline constexpr float kLogoX = 80.0f; // HEXADECA et sa ligne, à droite du logo DAFONK

    // Logo DAFONK, en haut à gauche, de la hauteur du nom et de sa ligne.
    inline const Rect kDafonk { 26.0f, 24.0f, 46.0f, 46.0f };

    // Bande de jeu, au-dessus des pads et de même largeur : scènes et crossfader, Freeze, Fill.
    inline const Rect kSceneA { 354.0f, 528.0f, 70.0f, 46.0f };
    inline const Rect kFader { 458.0f, 539.0f, 466.0f, 24.0f };
    inline const Rect kSceneB { 960.0f, 528.0f, 70.0f, 46.0f };
    inline const Rect kFreeze { 1050.0f, 528.0f, 98.0f, 46.0f };
    inline const Rect kFill { 1158.0f, 528.0f, 98.0f, 46.0f };

    // En bas à gauche : tempo, transport, mode des pads, page des pas.
    inline const Rect kTap { 40.0f, 490.0f, 86.0f, 34.0f };
    inline const Rect kClick { 40.0f, 544.0f, 86.0f, 34.0f };
    inline const Rect kRecord { 40.0f, 624.0f, 86.0f, 62.0f };
    inline const Rect kPlay { 133.0f, 624.0f, 86.0f, 62.0f };
    inline const Rect kStop { 226.0f, 624.0f, 86.0f, 62.0f };
    inline const Rect kModeKey { 40.0f, 726.0f, 200.0f, 44.0f };
    inline const Rect kChromKey { 248.0f, 726.0f, 64.0f, 44.0f };
    inline const Rect kStepPageKey { 40.0f, 820.0f, 130.0f, 38.0f };
    inline juce::Point<float> stepPageLed (int i) noexcept { return { 198.0f + 30.0f * (float) i, 844.0f }; }

    // Deux rangées de 8 pads dans leur cuvette : les pas, les pistes ou les touches du mode.
    inline const Rect kPadWell { 336.0f, 602.0f, 934.0f, 272.0f };

    inline Rect pad (int index) noexcept
    {
        const int at = index % kNumSteps, col = at % 8, row = at / 8;
        const float x = 349.0f + 113.5f * (float) col + (col >= 4 ? 8.0f : 0.0f);
        return { x, 628.0f + 128.0f * (float) row, 102.0f, 102.0f };
    }

    // Vue grille : le séquenceur dans la même cuvette, les touches de lot et la règle au-dessus de 8 lignes.
    inline Rect seqGroup (int group) noexcept { return { 346.0f + 70.0f * (float) group, 607.0f, 64.0f, 17.0f }; }
    inline float seqStepX (int column) noexcept { return 604.0f + 40.4f * (float) column + 5.0f * (float) (column / 4); }
    inline Rect seqRuler (int column) noexcept { return { seqStepX (column) - 2.0f, 607.0f, 40.4f, 17.0f }; }
    inline juce::Range<float> seqStepBand (int column) noexcept { return { seqStepX (column) - 3.0f, seqStepX (column) + 38.4f }; }
    inline float seqRowY (int row) noexcept { return 630.0f + 30.2f * (float) row; }
    inline Rect seqTrack (int row) noexcept { return { 346.0f, seqRowY (row), 34.0f, 25.0f }; }
    inline Rect seqName (int row) noexcept { return { 386.0f, seqRowY (row), 120.0f, 25.0f }; }
    inline Rect seqMute (int row) noexcept { return { 512.0f, seqRowY (row), 22.0f, 25.0f }; }
    inline Rect seqSolo (int row) noexcept { return { 539.0f, seqRowY (row), 22.0f, 25.0f }; }
    inline Rect seqMeter (int row) noexcept { return { 568.0f, seqRowY (row) + 1.0f, 5.0f, 23.0f }; }
    inline Rect seqLevel (int row) noexcept { return { 579.0f, seqRowY (row) + 3.0f, 19.0f, 19.0f }; }
    inline Rect seqCell (int row, int column) noexcept { return { seqStepX (column), seqRowY (row), 35.4f, 25.0f }; }
    inline Rect seqRow (int row) noexcept { return { 340.0f, seqRowY (row) - 2.5f, 926.0f, 30.2f }; }
}
