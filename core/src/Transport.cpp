#include "decatrack/core/Transport.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace decatrack
{
    namespace
    {
        constexpr std::int64_t kNoTick = std::numeric_limits<std::int64_t>::min();

        // Écart toléré entre la position annoncée par l'hôte et la position attendue
        // avant de considérer qu'il y a eu un saut (boucle, déplacement de la tête de lecture).
        // 0.01 noire = 5 ms à 120 BPM : au-delà de la gigue habituelle des hôtes.
        constexpr double kJumpTolerancePpq = 0.01;

        double clampBpm (double value) noexcept
        {
            if (! std::isfinite (value))
                return 120.0;

            return std::clamp (value, Transport::kMinBpm, Transport::kMaxBpm);
        }
    }

    void Transport::prepare (double newSampleRate) noexcept
    {
        sampleRate = (std::isfinite (newSampleRate) && newSampleRate > 0.0) ? newSampleRate : 44100.0;
        samplesPerQuarter = sampleRate * 60.0 / bpm;

        for (auto& tick : lastTick)
            tick = kNoTick;
    }

    void Transport::setInternalTempo (double newBpm) noexcept
    {
        internalBpm = clampBpm (newBpm);
    }

    void Transport::setInternalPlaying (bool shouldPlay) noexcept
    {
        internalPlaying = shouldPlay;
    }

    const HostPosition* Transport::selectClock (const HostPosition* host, bool tempoSync, bool playRequested) noexcept
    {
        if (host == nullptr)
        {
            internalPlaying = playRequested;
            return nullptr;
        }

        if (tempoSync)
            return host;

        internalPlaying = host->isPlaying;
        setTimeSignature (host->timeSigNumerator, host->timeSigDenominator);
        return nullptr;
    }

    void Transport::setTimeSignature (int numerator, int denominator) noexcept
    {
        timeSigNumerator = numerator > 0 ? numerator : 4;
        timeSigDenominator = denominator > 0 ? denominator : 4;
    }

    void Transport::beginBlock (const HostPosition* host, int numSamples) noexcept
    {
        const bool wasPlaying = playing;
        double position = 0.0;

        if (host != nullptr)
        {
            bpm = clampBpm (host->bpm);
            playing = host->isPlaying;
            setTimeSignature (host->timeSigNumerator, host->timeSigDenominator);
        }
        else
        {
            bpm = internalBpm;
            playing = internalPlaying;
        }

        samplesPerQuarter = sampleRate * 60.0 / bpm;
        startedThisBlock = playing && ! wasPlaying;
        stoppedThisBlock = wasPlaying && ! playing;

        if (host != nullptr && host->hasPpq && std::isfinite (host->ppqPosition))
        {
            position = host->ppqPosition;
        }
        else
        {
            // Horloge interne (ou hôte sans position musicale) : on repart de zéro à chaque lecture.
            if (startedThisBlock)
                internalPpq = 0.0;

            position = internalPpq;
        }

        jumpedThisBlock = playing && wasPlaying && std::abs (position - expectedNextPpq) > kJumpTolerancePpq;

        if (startedThisBlock || stoppedThisBlock || jumpedThisBlock)
            for (auto& tick : lastTick)
                tick = kNoTick;

        blockLength = std::max (numSamples, 0);
        blockStartPpq = position;
        expectedNextPpq = position + (playing ? blockLength / samplesPerQuarter : 0.0);

        if (playing)
            internalPpq = expectedNextPpq;
    }

    bool Transport::computeTickRange (double gridPpq, int gridSlot,
                                      std::int64_t& first, std::int64_t& last) noexcept
    {
        if (! playing || blockLength <= 0 || ! (gridPpq > 0.0)
            || gridSlot < 0 || gridSlot >= kMaxGridSlots)
            return false;

        if (lastGridPpq[gridSlot] != gridPpq)
        {
            lastGridPpq[gridSlot] = gridPpq;
            lastTick[gridSlot] = kNoTick;
        }

        // Une division appartient au bloc si sa position tombe dans [début, fin) à un demi-échantillon
        // près : c'est la même règle que l'arrondi à l'échantillon le plus proche.
        const double halfSample = 0.5 / samplesPerQuarter;
        const double blockEnd = blockStartPpq + blockLength / samplesPerQuarter;

        last = static_cast<std::int64_t> (std::ceil ((blockEnd - halfSample) / gridPpq)) - 1;

        // Lecture continue : on reprend juste après la dernière division émise, pour ne rien
        // sauter ni doubler quand la position de l'hôte varie légèrement d'un bloc à l'autre.
        if (lastTick[gridSlot] != kNoTick)
            first = lastTick[gridSlot] + 1;
        else
            first = static_cast<std::int64_t> (std::ceil ((blockStartPpq - halfSample) / gridPpq));

        if (last < first)
            return false;

        lastTick[gridSlot] = last;
        return true;
    }

    int Transport::sampleOffsetOfTick (std::int64_t tick, double gridPpq) const noexcept
    {
        const double offset = std::round ((static_cast<double> (tick) * gridPpq - blockStartPpq) * samplesPerQuarter);
        return static_cast<int> (std::clamp (offset, 0.0, static_cast<double> (blockLength - 1)));
    }
}
