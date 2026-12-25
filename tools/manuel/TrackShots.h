// Captures des 16 pistes : lot T9-T16 sur la grille ; mode TRACKS, piste master et mixer sur la façade.
#pragma once

#include "Bench.h"
#include "hardware/HardwareGeometry.h"

namespace
{
    // Clic à une position de référence.
    inline void press (Bench& b, juce::Point<float> position, int flags = kLeft)
    {
        b.click (position, flags);
        pump (100);
    }

    inline void runTracks (Bench& b, bool hardware)
    {
        namespace hw = decatrack::ui::hw;
        b.edit ([] (model::Project& p)
        {
            for (const int step : { 0, 4, 8, 12 })
                p.editPattern (0, 0).step (10, step).trig = model::TrigType::Sample;

            auto mix = p.trackMix (2);
            mix.mute = true;
            p.setTrackMix (2, mix);
            mix = p.trackMix (9);
            mix.cue = true;
            p.setTrackMix (9, mix);
        });

        if (hardware)
        {
            b.track (6);
            press (b, hw::kModeKey.getCentre()); // TRIG MODE
            b.shot ("facade-16-tracks", 2300);
            b.edit ([] (model::Project& p) { p.masterTrack = true; });
            press (b, hw::pad (10).getCentre()); // T11
            b.shot ("facade-17-master", 2300);
            press (b, hw::kMix.getCentre()); // MIX
            b.shot ("facade-18-mix", 400);
            return;
        }

        // Grille : le lot T9-T16.
        press (b, hw::seqGroup (1).getCentre());
        b.track (10);
        b.shot ("31-tracks", 2300);
    }
}
