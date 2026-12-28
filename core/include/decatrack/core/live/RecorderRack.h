#pragma once

#include "LooperMemory.h"
#include "Recorder.h"
#include "../Constants.h"
#include "../model/Project.h"
#include "../rt/SpscFifo.h"

#include <array>
#include <atomic>
#include <cstdint>

namespace decatrack::live
{
    // Pistes dont le recorder sert dans le projet (bit t = piste t) : un trig d'enregistrement, ou un
    // slot Ri choisi par une part (copie SAVE comprise) ou verrouillé sur un pas.
    std::uint32_t recorderTracks (const model::Project& project) noexcept;

    // Hors de RecorderRack : Apple clang refuse une structure imbriquée, à valeurs par défaut, dans SpscFifo.
    struct RecorderRequest
    {
        std::uint8_t track = 0;
        RecorderCommand command = RecorderCommand::Record;
    };

    // Les recorders des pistes (module 2.9) : tampons (alloués hors audio, seulement pour les pistes
    // qui s'en servent), touches reçues de l'interface, vues lues par les voix.
    class RecorderRack
    {
    public:
        using Request = RecorderRequest;

        // Hors du thread audio.
        void prepare (double sampleRate, double maxSeconds);
        void reserve (std::uint32_t trackMask) { memory.reserve (trackMask); } // tout thread hors audio
        std::size_t memoryBytes() const noexcept { return memory.bytes(); }  // tout thread

        // Thread d'interface : touche REC d'une piste. false : file pleine.
        bool pushCommand (int track, RecorderCommand command) noexcept;
        // Tout thread : état au dernier bloc.
        RecorderStatus status (int track) const noexcept;

        // Thread audio.
        void beginBlock (const LoopClock& clock, bool transportMoved, bool transportStopped) noexcept;
        bool popCommand (Request& request) noexcept { return commands.tryPop (request); }
        // Trig d'enregistrement ou touche : la vue suit tout de suite, pour les notes du même instant.
        void start (int track, const RecorderSetup& setup) noexcept
        {
            recorder (track).start (setup);
            publishView (track);
        }

        void command (int track, RecorderCommand command, const LoopClock& clock, model::LoopQuantize quantize,
                      const RecorderSetup& setup) noexcept
        {
            recorder (track).command (command, clock, quantize, setup);
            publishView (track);
        }

        // Actions armées dues à l'échantillon now, avant les trigs (voir Recorder::applyDue).
        void applyDue (std::int64_t now) noexcept
        {
            for (int t = 0; t < kNumTracks; ++t)
            {
                recorder (t).applyDue (now);
                publishView (t);
            }
        }

        Recorder& recorder (int track) noexcept { return recorders[static_cast<std::size_t> (track)]; }

        // Morceau [start, start + n) du bloc : écrit ce qu'enregistrent les pistes. inA / inB : entrée
        // à partir de start (nullptr : silence). internal nullptr : les pistes sans source interne
        // (avant les voix) ; sinon celles qui en ont une (après le mixage), internal[2 * s + canal]
        // étant le signal de la source s (0 : mix, 1.. : piste).
        // inC / inD : paire C D (nullptr : silence), pour les pistes dont la source est C ou D.
        void process (std::int64_t firstSample, const float* inA, const float* inB, int numSamples,
                      const float* const* internal = nullptr, const float* inC = nullptr, const float* inD = nullptr) noexcept;
        std::uint32_t internalSources() const noexcept; // bit s : la source s est enregistrée ou armée
        std::uint32_t writingTracks() const noexcept; // tampons qui changent (bit t)
        void endBlock() noexcept;                     // publie l'état

        // kNumTracks vues, à jour après chaque appel du thread audio (adresses stables).
        const sample::LiveBuffer* views() const noexcept { return buffers.data(); }

    private:
        struct Published
        {
            std::atomic<bool> recording { false }, armed { false }, filled { false };
            std::atomic<std::int64_t> frames { 0 }, target { 0 };
        };

        void publishView (int track) noexcept { buffers[static_cast<std::size_t> (track)] = recorder (track).view(); }
        void publishViews() noexcept;

        std::array<Recorder, kNumTracks> recorders {};
        std::array<sample::LiveBuffer, kNumTracks> buffers {};
        std::array<Published, kNumTracks> published {};
        LooperMemory memory;
        rt::SpscFifo<Request> commands { 64 };
    };
}
