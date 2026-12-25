#pragma once

#include "AudioBuffer.h"
#include "../Constants.h"
#include "../mix/GainRamp.h"
#include "../rt/SnapshotExchange.h"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

// Pré-écoute d'un fichier du navigateur de samples : hors des pistes, ajoutée après le moteur au mix
// principal ou à la Cue (jamais enregistrée). Le fichier est décodé sur un thread à part.
namespace decatrack::render
{
    struct PreviewClip
    {
        MultiChannelBuffer audio; // 1 ou 2 canaux
        double sampleRate = 0.0;
        double totalSeconds = 0.0; // durée du fichier ; audio s'arrête à SamplePreview::kMaxSeconds
        std::vector<float> overview;

        std::int64_t numFrames() const noexcept { return audio.numFrames(); }
    };

    // WAV, AIFF ou REX2. nullptr et error (en anglais) si le fichier est illisible ou vide.
    std::shared_ptr<const PreviewClip> loadPreviewClip (const std::filesystem::path& file, double maxSeconds,
                                                        std::string& error);

    class SamplePreview
    {
    public:
        static constexpr double kMaxSeconds = 60.0;
        static constexpr float kMinLevelDb = -48.0f, kMaxLevelDb = 6.0f;

        struct Status
        {
            std::filesystem::path file; // dernier fichier demandé, vide : aucun
            std::shared_ptr<const PreviewClip> clip; // nullptr : en cours de lecture du disque, ou refusé
            std::string error;
            bool loading = false;
        };

        explicit SamplePreview (bool startThread = true); // false : l'appelant appelle service()
        ~SamplePreview();

        SamplePreview (const SamplePreview&) = delete;
        SamplePreview& operator= (const SamplePreview&) = delete;

        void prepare (double hostSampleRate) noexcept; // hors audio

        // ---- Thread message ----
        void load (const std::filesystem::path& file, bool playWhenReady); // remplace la demande en cours
        void replay();                                                    // le fichier chargé, depuis le début
        void stop();
        Status status() const;
        std::uint64_t version() const noexcept { return changes.load (std::memory_order_acquire); }
        bool service(); // traite la demande en attente ; false : rien à faire
        void collectGarbage();

        // ---- Tous threads ----
        void setLevelDb (float db) noexcept;
        float levelDb() const noexcept { return level.load (std::memory_order_relaxed); }
        void setCue (bool toCue) noexcept { cueOut.store (toCue, std::memory_order_relaxed); }
        bool cue() const noexcept { return cueOut.load (std::memory_order_relaxed); }
        bool playing() const noexcept { return sounding.load (std::memory_order_relaxed); }
        float position() const noexcept { return shownPosition.load (std::memory_order_relaxed); } // 0..1 du clip

        // ---- Thread audio : ajoute au bus choisi (la Cue absente : au mix principal) ----
        void render (const AudioBlockView& output) noexcept;

    private:
        struct Request
        {
            std::shared_ptr<const PreviewClip> clip;     // nullptr : silence
            std::shared_ptr<const PreviewClip> previous; // fondu de sortie de ce qui sonnait
            std::uint64_t serial = 0, previousSerial = 0;
        };

        struct Voice
        {
            const PreviewClip* clip = nullptr;
            std::int64_t frame = 0; // trames de sortie jouées
        };

        void publish (std::shared_ptr<const PreviewClip> clip); // requestMutex pris
        bool addVoice (const Voice&, float* left, float* right, int numSamples, int fadeFrom, int fadeLength) const noexcept;
        void loaderLoop();

        // Demandes (message -> chargement) et publication (les deux écrivent, sous le verrou).
        mutable std::mutex requestMutex;
        std::condition_variable requestCondition;
        std::filesystem::path requested;
        std::uint64_t ticket = 0, served = 0;
        bool playRequested = false, stopping = false;
        Status current;
        std::filesystem::file_time_type currentTime {};
        std::shared_ptr<const PreviewClip> published;
        std::uint64_t publishedSerial = 0;
        rt::SnapshotExchange<Request> exchange;

        std::atomic<std::uint64_t> changes { 0 };
        std::atomic<float> level { -6.0f };
        std::atomic<bool> cueOut { false }, sounding { false };
        std::atomic<float> shownPosition { 0.0f };

        // Thread audio.
        double hostRate = 44100.0;
        std::uint64_t seenSerial = 0;
        Voice head, fading;
        int fadeLeft = 0;
        mix::GainRamp gain;
        bool gainSet = false;

        std::thread loader;
    };
}
