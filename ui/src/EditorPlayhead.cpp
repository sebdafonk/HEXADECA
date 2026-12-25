#include "PluginEditor.h"
#include "PluginProcessor.h"

// Têtes de lecture sur la forme d'onde : toutes les pistes qui jouent le sample montré.
namespace decatrack
{
    void DecaTrackEditor::refreshPlayheads()
    {
        std::vector<std::pair<float, bool>> heads;

        for (int t = 0; t < kNumTracks && shownSlot >= 0; ++t)
        {
            const auto head = processor.getEngine().playhead (t);
            // Même numérotation que shownSlot : les slots Static après les Flex et les enregistreurs.
            const int shown = head.slot + (head.streamed ? kNumFlexSlots + kNumRecorderSlots : 0);

            if (head.active && shown == shownSlot)
                heads.emplace_back (head.position, head.backwards);
        }

        if (heads == playheads)
            return;

        playheads = std::move (heads);
        repaint();
    }
}
