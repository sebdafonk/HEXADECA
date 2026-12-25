#include <decatrack/core/render/Metronome.h>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

using namespace decatrack;

namespace
{
    constexpr double kRate = 8000.0; // 120 BPM : un temps = 4000 échantillons
    constexpr int kBar = 16000;

    struct Run
    {
        std::vector<float> signal;
        int transportStart = -1;
    };

    Run run (int bars, bool enabled, int block, int total)
    {
        Transport transport;
        transport.prepare (kRate);
        transport.setInternalTempo (120.0);
        Metronome metronome;
        metronome.prepare (kRate);
        metronome.setCountInBars (bars);
        metronome.setEnabled (enabled);

        Run out { std::vector<float> (static_cast<std::size_t> (total), 0.0f) };
        std::vector<float> right (out.signal);

        for (int done = 0; done < total;)
        {
            int length = std::min (block, total - done);
            const int counting = metronome.countIn (true, 120.0, length);

            if (counting > 0)
                length = counting;

            transport.setInternalPlaying (counting == 0);
            transport.beginBlock (nullptr, length);

            if (transport.justStarted())
                out.transportStart = done;

            metronome.render (transport, out.signal.data() + done, right.data() + done, length);
            done += length;
        }

        return out;
    }

    bool clickAt (const std::vector<float>& s, int start)
    {
        const auto first = s.begin() + start;
        return std::any_of (first, first + 8, [] (float v) { return v != 0.0f; })
               && std::all_of (first - std::min (start, 100), first, [] (float v) { return v == 0.0f; });
    }
}

TEST_CASE ("Metronome precompte retarde le depart d'une ou deux mesures", "[metronome]")
{
    for (const int bars : { 0, 1, 2 })
    {
        const auto result = run (bars, false, 512, 3 * kBar);
        CHECK (result.transportStart == bars * kBar);

        for (int beat = 0; beat < bars * 4; ++beat)
            CHECK (clickAt (result.signal, beat * 4000));

        // Métronome coupé : silence après le pré-compte.
        CHECK (std::all_of (result.signal.begin() + bars * kBar, result.signal.end(),
                            [] (float v) { return v == 0.0f; }));
    }
}

TEST_CASE ("Metronome clique sur chaque temps, quelle que soit la taille des blocs", "[metronome]")
{
    const auto reference = run (1, true, 4096, 2 * kBar);

    for (int beat = 0; beat < 8; ++beat)
        CHECK (clickAt (reference.signal, beat * 4000));

    for (const int block : { 1, 37, 480 })
        CHECK (run (1, true, block, 2 * kBar).signal == reference.signal);
}

TEST_CASE ("Metronome arret pendant le precompte puis nouveau depart", "[metronome]")
{
    Metronome metronome;
    metronome.prepare (kRate);
    metronome.setCountInBars (2);

    std::vector<float> left (1000, 0.0f), right (1000, 0.0f);
    Transport transport;
    transport.prepare (kRate);
    transport.beginBlock (nullptr, 1000);

    CHECK (metronome.countIn (true, 120.0, 1000) == 1000);
    CHECK (metronome.countInBarsLeft() == 2);
    metronome.render (transport, left.data(), right.data(), 1000);
    CHECK (metronome.countIn (false, 120.0, 1000) == 0);
    CHECK (metronome.countInBarsLeft() == 0);
    CHECK (metronome.countIn (true, 120.0, 1000) == 1000); // repart du début
    CHECK (metronome.countInBarsLeft() == 2);
}
