#pragma once

#include "LiveTrack.h"
#include "Looper.h"
#include "LooperMemory.h"
#include "../Constants.h"
#include "../model/Part.h"
#include "../render/AudioBuffer.h"
#include "../rt/SpscFifo.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <vector>

namespace decatrack::live
{
    // Hors de LiveRack : Apple clang refuse une structure imbriquée, à valeurs par défaut, dans SpscFifo.
    struct LiveRequest
    {
        std::uint8_t track = 0;
        LooperCommand command = LooperCommand::Record;
    };

    // Les signaux des machines sans sample (module 2.10) : porte et niveau de chaque piste
    // (LiveTrack), loopers, envoi d'une piste à sa voisine et entrée du bloc.
    //
    // Thread audio, par bloc : beginBlock, réglages des pistes, takeCommands, puis pour chaque
    // morceau et chaque piste dans l'ordre : runLooper, puis render si la piste sonne.
    // pushCommand : thread d'interface (un seul).
    class LiveRack
    {
    public:
        // Hors du thread audio.
        void prepare (double sampleRate, int maxSegmentSamples);
        std::size_t memoryBytes() const noexcept { return memory.bytes(); } // tampons des loopers, tout thread
        void setMaxLoopSeconds (double seconds) noexcept { maxLoopSeconds = seconds; } // avant prepare
        void reserveLoopers (std::uint32_t trackMask) { memory.reserve (trackMask); }  // tout thread hors audio

        // Thread d'interface : touche du looper d'une piste. false : file pleine.
        bool pushCommand (int track, LooperCommand command) noexcept;
        // Tout thread : état du looper au dernier bloc.
        LooperStatus status (int track) const noexcept;
        // Thread d'interface : crêtes (0..1) de la boucle ou de l'enregistrement en cours, en bins colonnes
        // sur les trames [0, frames) ; lecture sans verrou du tampon que l'audio écrit (affichage seulement).
        // Renvoie le nombre de colonnes remplies (0 : pas de tampon).
        int peaks (int track, float* out, int bins) const noexcept;
        // Thread d'interface : copie la boucle (trames [0, frames)) en stéréo ; false : rien à copier
        // (vide, ou enregistrement en cours). Hors audio : alloue.
        bool copyLoop (int track, render::MultiChannelBuffer& out) const;

        // Entrée du prochain bloc (voir RenderProcessor::setInput) : paire A B, et paire C D si le bus
        // « Input CD » est actif (nullptr : silence).
        void setInput (const float* a, const float* b, const float* c, const float* d, int numSamples) noexcept;

        // Entrée du bloc à partir de start (nullptr si elle ne couvre pas numSamples), pour les
        // recorders (module 2.9). pair : 0 = A B, 1 = C D (model::inputPair).
        void input (int pair, int start, int numSamples, const float*& a, const float*& b) const noexcept
        {
            const auto& x = inputs[static_cast<std::size_t> (pair) * 2];
            const auto& y = inputs[static_cast<std::size_t> (pair) * 2 + 1];
            const bool covered = x != nullptr && y != nullptr && start + numSamples <= inputSamples;
            a = covered ? x + start : nullptr;
            b = covered ? y + start : nullptr;
        }

        void beginBlock (const LoopClock& clock, bool transportMoved, bool transportStopped) noexcept;
        // Après les réglages du bloc (QNT) : les touches pressées depuis le bloc précédent.
        void takeCommands (const LoopClock& clock) noexcept;
        void endBlock() noexcept; // oublie l'entrée, publie l'état des loopers

        // Machine en vigueur d'une piste ; continuous : porte ouverte sans attendre de trig.
        void setMachine (int track, model::MachineType machine, bool continuous, bool snap) noexcept;

        LiveTrack& track (int index) noexcept { return tracks[static_cast<std::size_t> (index)]; }
        const LiveTrack& track (int index) const noexcept { return tracks[static_cast<std::size_t> (index)]; }
        Looper& looper (int index) noexcept { return loopers[static_cast<std::size_t> (index)]; }

        bool isSounding (int index) const noexcept { return track (index).isSounding(); }
        bool takesNeighbor (int index) const noexcept { return track (index).uses (LiveSource::Neighbor); }

        // Morceau [start, start + n) du bloc : fait avancer le looper de la piste (avant render).
        void runLooper (int track, const LoopClock& clock, int start, int numSamples) noexcept;
        // Ajoute la source de la piste (après porte et niveaux) à left / right.
        void render (int track, int start, float* left, float* right, int numSamples) noexcept;

        // Envoi de la piste précédente, écrit par le mixeur et lu par la suivante.
        float* feedLeft() noexcept { return feed.data(); }
        float* feedRight() noexcept { return feed.data() + capacity; }
        void clearFeed (int numSamples) noexcept;

    private:
        using Request = LiveRequest;

        struct Published
        {
            std::atomic<std::uint8_t> state { 0 };
            std::atomic<bool> armed { false }, synced { false }, backwards { false };
            std::atomic<std::int64_t> frames { 0 };
            std::atomic<float> position { 0.0f };
            std::atomic<double> quarters { 0.0 };
        };

        std::array<LiveTrack, kNumTracks> tracks {};
        std::array<Looper, kNumTracks> loopers {};
        int masterTrack = -1; // Pickup maître : le premier à avoir enregistré une boucle
        std::array<Published, kNumTracks> published {};
        LooperMemory memory;
        double maxLoopSeconds = kMaxLoopSeconds;
        rt::SpscFifo<Request> commands { 64 };

        std::vector<float> feed, loop; // 2 x capacity
        int capacity = 0;
        std::array<const float*, kNumInputChannels> inputs {}; // A, B, C, D
        int inputSamples = 0;
    };
}
