#pragma once

#include <cstdint>

namespace decatrack
{
    // Position fournie par l'hôte au début d'un bloc (traduite depuis juce::AudioPlayHead par le plugin).
    struct HostPosition
    {
        bool isPlaying = false;
        double bpm = 120.0;
        bool hasPpq = false;           // certains hôtes ne donnent pas la position musicale
        double ppqPosition = 0.0;      // en noires depuis le début du morceau
        int timeSigNumerator = 4;
        int timeSigDenominator = 4;
    };

    // Horloge musicale précise à l'échantillon.
    //
    // À chaque bloc, beginBlock() fixe la position (en noires, « ppq ») du premier échantillon,
    // soit d'après l'hôte, soit d'après l'horloge interne (standalone ou hôte sans position).
    // forEachGridTick() donne ensuite l'échantillon exact de chaque division de grille
    // (ex. 0.25 noire = double-croche) qui tombe dans le bloc.
    //
    // Tout est noexcept, sans allocation : appelé depuis le thread audio.
    class Transport
    {
    public:
        static constexpr double kMinBpm = 20.0;
        static constexpr double kMaxBpm = 400.0;

        void prepare (double sampleRate) noexcept;

        // Horloge interne, utilisée quand beginBlock reçoit host == nullptr.
        void setInternalTempo (double bpm) noexcept;
        void setInternalPlaying (bool shouldPlay) noexcept;

        // Horloge interne, avant beginBlock : lecture demandée, départ au prochain bloc, et sa
        // position (noires).
        bool internalRunning() const noexcept { return internalPlaying; }
        bool internalStarting() const noexcept { return internalPlaying && ! playing; }
        double nextInternalPpq() const noexcept { return internalStarting() ? 0.0 : internalPpq; }

        // Choisit l'horloge du bloc, avant applyTempo et beginBlock. Renvoie l'hôte à suivre, ou nullptr
        // pour l'horloge interne. Sans hôte, elle joue à la demande (playRequested). Avec un hôte et sans
        // tempoSync, l'hôte la lance et l'arrête ; son tempo et sa position sont ignorés (la mesure est
        // reprise) : chaque lecture part du début.
        const HostPosition* selectClock (const HostPosition* host, bool tempoSync, bool playRequested) noexcept;

        // host == nullptr : horloge interne. Sinon : on suit l'hôte (tempo, position, lecture).
        void beginBlock (const HostPosition* host, int numSamples) noexcept;

        // Après beginBlock.
        bool isPlaying() const noexcept { return playing; }
        bool justStarted() const noexcept { return startedThisBlock; }  // passage arrêt -> lecture
        bool justStopped() const noexcept { return stoppedThisBlock; }  // passage lecture -> arrêt
        bool jumped() const noexcept { return jumpedThisBlock; }        // saut de position (boucle, déplacement)
        double getBpm() const noexcept { return bpm; }
        double getSampleRate() const noexcept { return sampleRate; }
        double getBlockStartPpq() const noexcept { return blockStartPpq; }
        int getBlockLength() const noexcept { return blockLength; }
        double getSamplesPerQuarter() const noexcept { return samplesPerQuarter; }
        int getTimeSigNumerator() const noexcept { return timeSigNumerator; }
        int getTimeSigDenominator() const noexcept { return timeSigDenominator; }

        // Position musicale d'un échantillon du bloc.
        double ppqAtSample (int sampleOffset) const noexcept
        {
            return blockStartPpq + sampleOffset / samplesPerQuarter;
        }

        // Appelle callback (sampleOffset, tickIndex) pour chaque division de grille du bloc,
        // dans l'ordre. tickIndex = numéro absolu de la division (floor (ppq / gridPpq)),
        // ce qui donne directement le pas : tickIndex % longueurDuPattern.
        // Une même division n'est jamais émise deux fois, même si l'hôte donne des positions
        // légèrement imprécises d'un bloc à l'autre. Une grille par appelant (gridSlot).
        template <typename Callback>
        void forEachGridTick (double gridPpq, Callback&& callback, int gridSlot = 0) noexcept;

        static constexpr int kMaxGridSlots = 4;

    private:
        void setTimeSignature (int numerator, int denominator) noexcept;
        bool computeTickRange (double gridPpq, int gridSlot, std::int64_t& first, std::int64_t& last) noexcept;
        int sampleOffsetOfTick (std::int64_t tick, double gridPpq) const noexcept;

        double sampleRate = 44100.0;
        double bpm = 120.0;
        double samplesPerQuarter = 22050.0;
        int timeSigNumerator = 4;
        int timeSigDenominator = 4;

        double internalBpm = 120.0;
        bool internalPlaying = false;
        double internalPpq = 0.0;

        bool playing = false;
        bool startedThisBlock = false;
        bool stoppedThisBlock = false;
        bool jumpedThisBlock = false;
        double blockStartPpq = 0.0;
        double expectedNextPpq = 0.0;
        int blockLength = 0;

        // Dernière division émise, par grille (pour ne jamais émettre deux fois la même).
        std::int64_t lastTick[kMaxGridSlots] = { -1, -1, -1, -1 };
        double lastGridPpq[kMaxGridSlots] = { 0.0, 0.0, 0.0, 0.0 };
    };

    template <typename Callback>
    void Transport::forEachGridTick (double gridPpq, Callback&& callback, int gridSlot) noexcept
    {
        std::int64_t first = 0, last = -1;

        if (! computeTickRange (gridPpq, gridSlot, first, last))
            return;

        for (auto tick = first; tick <= last; ++tick)
            callback (sampleOffsetOfTick (tick, gridPpq), tick);
    }
}
