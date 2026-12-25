#pragma once

#include "SampleCache.h"
#include "StaticStream.h"
#include "../Constants.h"
#include "../rt/SnapshotExchange.h"

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace decatrack::sample
{
    enum class SlotKind
    {
        Flex,
        Static,
    };

    enum class SlotState
    {
        Empty,
        Loading,
        Ready,
        Failed,
    };

    // État d'un slot vu par l'UI (copie, thread message).
    struct SlotStatus
    {
        SlotState state = SlotState::Empty;
        std::filesystem::path file;
        std::string error;          // si Failed (en anglais)
        double sampleRate = 0.0;
        int numChannels = 0;
        std::int64_t numFrames = 0;
        std::vector<float> overview; // slot prêt : aperçu de forme d'onde, sinon vide
    };

    // Samples prêts, tels que les voit le thread audio : un état immuable, publié en bloc.
    // Les shared_ptr y sont seulement lus (get()) par l'audio : aucun compteur ne bouge sur ce thread.
    struct SampleSlotTable
    {
        std::array<std::shared_ptr<const SampleData>, kNumFlexSlots> flex {};
        std::array<std::shared_ptr<const StaticSample>, kNumStaticSlots> statics {};

        const SampleData* flexSample (int slot) const noexcept
        {
            return slot >= 0 && slot < kNumFlexSlots ? flex[static_cast<std::size_t> (slot)].get() : nullptr;
        }

        const StaticSample* staticSample (int slot) const noexcept
        {
            return slot >= 0 && slot < kNumStaticSlots ? statics[static_cast<std::size_t> (slot)].get() : nullptr;
        }
    };

    struct SampleManagerConfig
    {
        std::shared_ptr<SampleCache> cache;          // nullptr : cache commun du processus
        int numStreams = kNumTracks * kVoicesPerTrack; // un flux Static par voix
        StaticStreamConfig stream;
        std::int64_t staticPreloadFrames = 32768;    // début de chaque sample Static gardé en RAM
        bool startThreads = true;                    // false : l'appelant appelle serviceLoads / serviceStreams
        std::chrono::milliseconds streamPollInterval { 2 };
    };

    // Gestionnaire de samples d'une instance : slots Flex et Static, chargement en arrière-plan.
    //
    // Threads :
    // - message : loadFlex / loadStatic / unload (non bloquants : la demande est mise en file), status ;
    // - chargement : décode (via SampleCache) et publie un nouveau SampleSlotTable ;
    // - streaming : remplit les StaticStream et détruit les tableaux rendus par l'audio, donc les
    //   samples lâchés (libération différée : jamais sur le thread audio) ;
    // - audio : acquireSlots() une fois par bloc, puis lecture. Sans verrou ni allocation.
    //
    // Un pointeur obtenu par acquireSlots() (et les samples qu'il désigne) reste valide jusqu'au
    // prochain acquireSlots(). Les voix ne gardent pas de pointeur de sample d'un bloc à l'autre :
    // elles le relisent par numéro de slot (le StaticStream garde le sien en sécurité).
    class SampleManager
    {
    public:
        explicit SampleManager (SampleManagerConfig config = {});
        ~SampleManager();

        SampleManager (const SampleManager&) = delete;
        SampleManager& operator= (const SampleManager&) = delete;

        // ---- Thread message ----
        bool loadFlex (int slot, const std::filesystem::path& file);
        bool loadStatic (int slot, const std::filesystem::path& file);
        bool unload (SlotKind kind, int slot);

        SlotStatus status (SlotKind kind, int slot) const;
        SlotState state (SlotKind kind, int slot) const; // sans copier l'aperçu
        std::uint64_t statusVersion() const noexcept { return version.load (std::memory_order_acquire); }

        // Attend que toutes les demandes soient traitées (en mode manuel, les traite ici).
        bool waitUntilIdle (std::chrono::milliseconds timeout = std::chrono::seconds (30));

        SampleCache& cache() const noexcept { return *sampleCache; }

        // ---- Mode manuel (startThreads = false) : appelés par le propriétaire ----
        bool serviceLoads();     // traite une demande ; false si la file était vide
        void serviceStreams();   // commandes, ramassage, lecture disque

        // ---- Thread audio ----
        const SampleSlotTable* acquireSlots() noexcept { return exchange.acquireLatest(); }
        StaticStream& stream (int index) noexcept { return *streams[static_cast<std::size_t> (index)]; }
        int numStreams() const noexcept { return static_cast<int> (streams.size()); }

    private:
        struct Request
        {
            SlotKind kind = SlotKind::Flex;
            int slot = 0;
            std::filesystem::path file; // vide : décharger
            std::uint64_t ticket = 0;
        };

        bool enqueue (SlotKind kind, int slot, const std::filesystem::path& file);
        bool isLatest (const Request& request) const;
        void process (const Request& request);
        void setStatus (SlotKind kind, int slot, const SlotStatus& status);
        void loaderLoop();
        void streamerLoop();

        static bool isValidSlot (SlotKind kind, int slot) noexcept
        {
            return slot >= 0 && slot < (kind == SlotKind::Flex ? kNumFlexSlots : kNumStaticSlots);
        }

        const SampleManagerConfig config;
        std::shared_ptr<SampleCache> sampleCache;

        // Demandes (message -> chargement).
        mutable std::mutex requestMutex;
        std::condition_variable requestCondition;
        std::deque<Request> requests;
        std::array<std::uint64_t, kNumFlexSlots> latestFlexTicket {};
        std::array<std::uint64_t, kNumStaticSlots> latestStaticTicket {};
        std::uint64_t nextTicket = 0;
        int requestsInProgress = 0;
        bool stopping = false;

        // État lisible par l'UI.
        mutable std::mutex statusMutex;
        std::array<SlotStatus, kNumFlexSlots> flexStatus {};
        std::array<SlotStatus, kNumStaticSlots> staticStatus {};
        std::atomic<std::uint64_t> version { 0 };

        // Tableau courant côté chargement, et échange vers l'audio.
        SampleSlotTable latest;
        rt::SnapshotExchange<SampleSlotTable> exchange;

        std::vector<std::unique_ptr<StaticStream>> streams;
        std::vector<std::uint8_t> streamScratch;

        std::mutex streamerMutex;
        std::condition_variable streamerCondition;
        std::thread loaderThread;
        std::thread streamerThread;
    };
}
