#pragma once

#include "PlayRegion.h"
#include "SampleData.h"
#include "../rt/SpscFifo.h"

#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

namespace decatrack::sample
{
    struct StaticStreamConfig
    {
        int blockFrames = 4096; // trames par bloc lu sur le disque
        int numBlocks = 8;      // blocs en circulation (tampon d'avance = blockFrames * numBlocks)
        int commandCapacity = 64;
    };

    // Hors de StaticStream : Apple clang refuse une structure imbriquée, à valeurs par défaut, dans SpscFifo.
    struct StaticStreamCommand
    {
        const StaticSample* sample = nullptr;
        std::uint32_t generation = 0;
        PlayRegion region;
        std::int64_t startFrame = 0; // premier index de la zone à lire sur le disque
    };

    // Hors de StaticStream : Apple clang refuse une structure imbriquée, à valeurs par défaut, dans SpscFifo.
    struct StaticStreamBlock
    {
        std::uint32_t block = 0;
        std::uint32_t generation = 0;
        std::int64_t startFrame = 0;
        std::int32_t numFrames = 0;
    };

    // Lecture en streaming d'un sample Static, pour UN lecteur (une voix).
    //
    // Côté audio : start() choisit le sample et la zone jouée (PlayRegion : sens, boucle, aller-retour),
    // read() rend les trames suivantes dans l'ordre de la lecture. Le début vient du preload du
    // StaticSample (début ou fin du fichier : aucune attente au déclenchement) ; la suite arrive par
    // blocs que le thread de streaming lit sur le disque, à rebours s'il le faut. Il lit en avance à
    // travers les boucles : reboucler ne coûte aucun trou.
    //
    //   audio --(commandes : sample, génération, zone, position)--> streaming
    //   audio --(blocs libres)--> streaming --(blocs remplis, étiquetés)--> audio
    //
    // Chaque start() / stop() change de génération : les blocs d'une génération périmée sont rendus
    // sans être lus. Si le bloc attendu n'est pas encore là (sous-remplissage), read() écrit du
    // silence, avance quand même (le son reste calé sur le temps) et incrémente les compteurs.
    // Il n'attend jamais.
    //
    // Durée de vie : le sample passé à start() doit venir du tableau de slots courant. Le thread de
    // streaming en prend une référence (takeCommands) avant que ce tableau puisse être détruit
    // (voir SampleManager::serviceStreams), et la garde tant que ce flux le joue.
    class StaticStream
    {
    public:
        explicit StaticStream (const StaticStreamConfig& config = {});

        StaticStream (const StaticStream&) = delete;
        StaticStream& operator= (const StaticStream&) = delete;

        // ---- Thread audio : noexcept, sans allocation ni verrou ----

        // Joue la zone region du sample, depuis son index 0. false si la file de commandes est pleine
        // (le flux reste alors arrêté et droppedCommands() augmente).
        bool start (const StaticSample* sample, const PlayRegion& region) noexcept;

        // Joue sample vers l'avant, de startFrame à la fin du fichier.
        bool start (const StaticSample* sample, std::int64_t startFrame) noexcept;
        void stop() noexcept;

        // Écrit numFrames trames dans dest[0 .. numDestChannels). Un sample mono est copié sur
        // tous les canaux ; au-delà de la fin de la zone, ou arrêté : silence.
        void read (float* const* dest, int numDestChannels, int numFrames) noexcept;

        bool isPlaying() const noexcept { return active; }
        std::int64_t position() const noexcept { return nextFrame; } // index dans la zone (PlayRegion)

        // ---- Tous threads ----
        std::uint64_t underrunFrames() const noexcept { return underrunFrameCount.load (std::memory_order_relaxed); }
        std::uint64_t underrunEvents() const noexcept { return underrunEventCount.load (std::memory_order_relaxed); }
        std::uint64_t droppedCommands() const noexcept { return droppedCommandCount.load (std::memory_order_relaxed); }
        std::uint64_t readErrors() const noexcept { return readErrorCount.load (std::memory_order_relaxed); }

        // ---- Thread de streaming ----

        // Prend en compte les commandes de l'audio (et une référence au sample joué).
        void takeCommands();

        // Lit sur le disque autant de blocs que possible. Renvoie le nombre de blocs remplis.
        int fill (std::vector<std::uint8_t>& scratch);

        // Sample tenu par le thread de streaming (tests, diagnostic).
        const StaticSample* ownedSample() const noexcept { return owned.get(); }

    private:
        using Command = StaticStreamCommand;

        using FilledBlock = StaticStreamBlock;

        float* blockChannel (std::uint32_t block, int channel) noexcept;
        bool startAt (const StaticSample* sample, const PlayRegion& newRegion, std::int64_t index) noexcept;
        void sendCommand (const StaticSample* sample, std::int64_t diskStart) noexcept;
        void recycleBlocks() noexcept;
        bool acquireBlockFor (std::int64_t frame) noexcept;
        void copyOut (float* const* dest, int numDestChannels, int destOffset,
                      const float* const* source, int numSourceChannels, int numFrames, bool backwards) noexcept;

        // Thread de streaming (StaticStreamDisk.cpp) : lecture du disque par morceaux alignés gardés en
        // mémoire, pour qu'une boucle très courte ne relise pas le fichier à chaque tour.
        struct Chunk
        {
            std::int64_t first = -1; // trame du fichier ; -1 : vide
            std::int64_t count = 0;
        };

        int chunkFor (std::int64_t frame, std::vector<std::uint8_t>& scratch);
        float* chunkChannel (int chunk, int channel) noexcept;
        void readRun (const FrameRun& run, std::int64_t count, float* const* dest, std::vector<std::uint8_t>& scratch);

        const int blockFrames;
        const int numBlocks;
        std::vector<float> storage; // numBlocks * kMaxSampleChannels * blockFrames

        rt::SpscFifo<Command> commands;           // audio -> streaming
        rt::SpscFifo<std::uint32_t> freeBlocks;   // audio -> streaming
        rt::SpscFifo<FilledBlock> filledBlocks;   // streaming -> audio

        // Thread audio.
        const StaticSample* playing = nullptr;
        PlayRegion region;
        std::uint32_t generation = 0;
        std::int64_t nextFrame = 0;   // index dans la zone, comme les blocs
        std::int64_t memoryUntil = 0; // avant cet index : lu dans le preload
        bool active = false;
        bool inUnderrun = false;
        bool hasCurrent = false;
        FilledBlock current;

        // Thread de streaming.
        std::shared_ptr<const StaticSample> owned;
        std::uint32_t workerGeneration = 0;
        PlayRegion workerRegion;
        std::int64_t workerNextFrame = 0;
        std::vector<float> chunkStorage; // 2 * kMaxSampleChannels * blockFrames
        Chunk chunks[2];
        int lastChunk = 0;

        std::atomic<std::uint64_t> underrunFrameCount { 0 };
        std::atomic<std::uint64_t> underrunEventCount { 0 };
        std::atomic<std::uint64_t> droppedCommandCount { 0 };
        std::atomic<std::uint64_t> readErrorCount { 0 };
    };
}
