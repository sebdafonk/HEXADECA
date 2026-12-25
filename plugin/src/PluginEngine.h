#pragma once

#include <decatrack/core/Constants.h>
#include <decatrack/core/Transport.h>
#include <decatrack/core/mix/MixerMeters.h>
#include <decatrack/core/model/Project.h>
#include <decatrack/core/render/SamplePreview.h>
#include <decatrack/core/render/SamplerProcessor.h>
#include <decatrack/core/rt/SnapshotExchange.h>
#include <decatrack/core/sample/SampleManager.h>
#include <decatrack/core/session/ProjectSession.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace decatrack
{
    class MidiRemote;

    // Moteur du noyau dans le plugin : séquenceur, voix et mixeur (render::SamplerProcessor),
    // gestionnaire de samples avec ses threads, projet édité par session::ProjectSession et publié
    // vers l'audio par SnapshotExchange.
    //
    // Nouveau projet (module 1.5) : le projet de démonstration avec le kit de démo synthétique
    // (render::DemoKit, écrit dans le dossier temporaire) dans les slots Flex 0..kNumTracks-1.
    // L'état rendu par l'hôte le remplace.
    //
    // Threads : process, currentTick et meters sur l'audio (sans verrou) ; tout le reste hors audio,
    // sous un verrou de session que l'audio ne prend jamais (l'hôte peut demander l'état depuis un
    // autre thread que l'UI).
    //
    // Bus : le tampon de JUCE ne contient que les canaux des bus actifs, à la suite. updateLayout
    // (hors audio, dans prepareToPlay) calcule où tombe chaque bus ; process construit la vue du
    // noyau (bus b = canaux 2b et 2b + 1, pointeur nul si le bus est inactif).
    class PluginEngine
    {
    public:
        PluginEngine(); // thread message

        // Hors audio. standalone : les sorties séparées existent toutes (routage ASIO) mais ne
        // retirent rien du mix principal (aucune n'est « activée par l'hôte »).
        void prepare (double sampleRate, int maxBlockSize);
        void updateLayout (const juce::AudioProcessor& processor, bool standalone);

        // Thread audio (module 2.10), avant que l'appelant vide le tampon : garde l'entrée du bloc.
        void captureInput (const juce::AudioBuffer<float>& buffer) noexcept;

        // Thread audio, avant que l'appelant vide le tampon MIDI : garde les notes du bloc.
        void captureMidi (const juce::MidiBuffer& midi, const MidiRemote& remote) noexcept;

        // Thread audio : transport.beginBlock déjà appelé, buffer et midi vidés par l'appelant.
        // Traite les length échantillons à partir de start (tout le bloc de l'hôte, sauf au passage
        // d'un pattern à un autre tempo).
        void process (Transport& transport, juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi,
                      int start, int length) noexcept;

        mix::MixerMeters& meters() noexcept { return sampler.meters(); }

        // Tous threads : dernier pas de la grille du séquenceur (Sequencer::currentTick), -1 à l'arrêt.
        std::int64_t currentTick() const noexcept { return tick.load (std::memory_order_relaxed); }
        // Idem pour une piste qui a sa propre vitesse (Sequencer::currentTrackTick).
        std::int64_t currentTrackTick (int track) const noexcept { return trackTick[static_cast<std::size_t> (track)].load (std::memory_order_relaxed); }

        // Tous threads (module 2.8) : pattern en cours (identifiant global), rang dans la chaîne, et
        // vrai quand un autre pattern attend la fin de celui-ci.
        int currentPattern() const noexcept { return patternPlaying.load (std::memory_order_relaxed); }
        int chainPosition() const noexcept { return patternEntry.load (std::memory_order_relaxed); }
        bool changePending() const noexcept { return patternQueued.load (std::memory_order_relaxed); }

        // Tous threads : mode Fill du séquenceur (conditions FILL / !FILL). État de jeu, pas du projet.
        void setFill (bool active) noexcept { sampler.setFill (active); }
        bool fillActive() const noexcept { return sampler.fillActive(); }

        // Tous threads : one-shots (2d). Réarmés aussi à chaque projet chargé. État de jeu, pas du projet.
        void armOneShots (std::uint32_t tracks, bool play = true, bool record = true) noexcept { sampler.armOneShots (tracks, play, record); }
        void disarmOneShots (std::uint32_t tracks, bool play = true, bool record = true) noexcept { sampler.disarmOneShots (tracks, play, record); }
        std::uint32_t spentOneShots() const noexcept { return sampler.spentOneShots(); }
        std::uint32_t spentRecordOneShots() const noexcept { return sampler.spentRecordOneShots(); }
        // Tous threads : pistes au delay gelé en direct (touche FREEZE). État de jeu, pas du projet.
        void setFreeze (std::uint32_t tracks, int time, int rate) noexcept { sampler.setFreeze (tracks, time, rate); }
        std::uint32_t freezeMask() const noexcept { return sampler.freezeMask(); }
        int freezeTime() const noexcept { return sampler.freezeTime(); }
        int freezeRate() const noexcept { return sampler.freezeRate(); }

        // Looper d'une piste Pickup (module 2.10). Commande : thread message ; état : tous threads.
        void looperCommand (int track, live::LooperCommand command) noexcept { sampler.looperCommand (track, command); }
        live::LooperStatus looperStatus (int track) const noexcept { return sampler.looperStatus (track); }
        bool looperCopy (int track, render::MultiChannelBuffer& out) const { return sampler.looperCopy (track, out); }
        int looperPeaks (int track, float* out, int bins) const noexcept { return sampler.looperPeaks (track, out, bins); }

        // Recorder d'une piste (module 2.9). Commande : thread message ; état : tous threads.
        void recorderCommand (int track, live::RecorderCommand command)
        {
            sampler.reserveRecorders (std::uint32_t { 1 } << track); // alloue son tampon s'il le faut
            sampler.recorderCommand (track, command);
        }

        live::RecorderStatus recorderStatus (int track) const noexcept { return sampler.recorderStatus (track); }

        // Thread message : jeu en direct des touches CHROM et SLICE (SamplerProcessor::playNote).
        void playNote (int track, int semitones, int slice, int slot = 0,
                       std::optional<render::KeyboardAction> pad = std::nullopt, int velocity = 0, int retrig = 0) noexcept
        {
            sampler.playNote (track, semitones, slice, slot, pad, velocity, retrig);
        }
        void releaseNote (int track) noexcept { sampler.releaseNote (track); }

        // Clavier MIDI (SamplerProcessor::setKeyboard) ; popKeyboardNote : thread message.
        void setKeyboard (const render::KeyboardSetup& setup) noexcept { sampler.setKeyboard (setup); }
        bool popKeyboardNote (render::KeyboardNote& note) noexcept { return sampler.popKeyboardNote (note); }

        // Enregistrement des notes sur les pas (SamplerProcessor::setRecordTrack).
        void setRecordTrack (int track, std::optional<render::KeyboardAction> pads = std::nullopt) noexcept
        {
            sampler.setRecordTrack (track, pads);
        }
        bool popRecordedNote (render::RecordedNote& note) noexcept { return sampler.popRecordedNote (note); }

        // Tous threads : pistes qui sonnent (bit t), pour les indicateurs de l'écran.
        std::uint32_t soundingTracks() const noexcept { return sampler.soundingTracks(); }
        voice::Playhead playhead (int track) const noexcept { return sampler.playhead (track); }

        // Tous threads : position du crossfader (module 2.7), gardée avec le projet à la sauvegarde.
        void setCrossfader (float position) noexcept { sampler.setCrossfader (position); }

        // ---- Hors audio (verrou de session) ----
        template <typename EditFn>
        bool edit (std::string_view label, EditFn&& fn, std::uint64_t mergeId = 0)
        {
            const std::scoped_lock lock (sessionMutex);
            const bool changed = session.perform (label, std::forward<EditFn> (fn), mergeId);
            reserveLoopers();
            return changed;
        }

        // Pré-écoute d'un preset ou d'un kit : l'audio joue other sans que le projet ni l'historique changent ;
        // endAudition (ou toute modification) rend le projet.
        void audition (const model::Project& other)
        {
            const std::scoped_lock lock (sessionMutex);
            sampler.reserveLoopers (other);
            session.audition (other);
        }

        void endAudition()
        {
            const std::scoped_lock lock (sessionMutex);
            session.endAudition();
        }

        bool select (const model::PatternSelection& selection); // pattern joué ou chaîne, hors undo
        bool setSceneMute (int side, bool muted); // côté A ou B du crossfader, hors undo
        bool undo();
        bool redo();
        std::string undoLabel() const; // étape qu'undo / redo annulerait (vide : aucune)
        std::string redoLabel() const;

        model::Project project() const;           // copie (bon marché : copy-on-write)
        std::uint64_t revision() const;
        double tempo() const;
        bool tempoSync() const; // Project::tempoSync

        // Audio, horloge interne : tempo par pattern (voir RenderProcessor::applyTempo).
        int applyTempo (Transport& transport, int maxSamples) noexcept { return sampler.applyTempo (transport, maxSamples); }

        std::vector<std::uint8_t> saveState();
        model::LoadError loadState (const void* data, int size);

        // ---- Projets en fichier (module 2.12) ----
        void newProject (bool withDemoKit);
        void adoptProject (model::Project project); // projet converti d'un autre format
        model::LoadError openProject (const std::filesystem::path& file);
        bool saveProject (const std::filesystem::path& file);
        std::filesystem::path projectFile() const; // vide : jamais enregistré
        bool projectModified() const;

        // Samples introuvables, et recherche dans un dossier (une étape d'undo) : nombre relié. Les
        // samples revenus à leur place sont aussi rechargés.
        int missingSampleCount() const;
        void retryFailedSamples(); // un fichier revenu à sa place est rechargé
        int relinkSamples (const std::filesystem::path& folder);

        sample::SlotStatus sampleStatus (sample::SlotKind kind, int slot) const { return samples.status (kind, slot); }
        sample::SlotState sampleState (sample::SlotKind kind, int slot) const { return samples.state (kind, slot); }
        std::uint64_t samplesVersion() const noexcept { return samples.statusVersion(); }

        // Memory meter (thread message) : samples en RAM (cache commun aux instances), budget Flex et
        // tampons d'enregistrement de cette instance.
        std::size_t sampleBytes() const { return samples.cache().bytesInUse(); }
        std::size_t sampleBudgetBytes() const { return samples.cache().budgetBytes(); }
        std::size_t recordBytes() const noexcept { return sampler.recordMemoryBytes(); }

        void collectGarbage();

        // Pré-écoute du navigateur de samples : hors des pistes, ajoutée après le moteur.
        render::SamplePreview& preview() noexcept { return samplePreview; }
        void renderPreview (juce::AudioBuffer<float>& buffer) noexcept; // thread audio

    private:
        // Verrou de session pris : alloue les tampons des pistes passées en Pickup (module 2.10).
        void reserveLoopers() { sampler.reserveLoopers (session.current()); }

        sample::SampleManager samples;
        rt::SnapshotExchange<model::Project> projects;
        render::SamplerProcessor sampler;
        render::SamplePreview samplePreview;

        mutable std::mutex sessionMutex;
        session::ProjectSession session;

        std::atomic<std::int64_t> tick { -1 };
        std::array<std::atomic<std::int64_t>, kNumTracks> trackTick {};
        std::atomic<int> patternPlaying { 0 };
        std::atomic<int> patternEntry { 0 };
        std::atomic<bool> patternQueued { false };
        std::array<int, kNumOutputChannels> channelIndex {}; // index dans le tampon JUCE, -1 : absent
        std::array<float*, kNumOutputChannels> channelPointers {};
        std::uint32_t hostOutputs = 0;

        // Entrée (module 2.10) : index dans le tampon JUCE (-1 : absente) et copie du bloc.
        std::array<int, kNumInputChannels> inputIndex { -1, -1, -1, -1 }; // A, B, C, D
        seq::MidiEventBuffer midiCopy; // notes du bloc (offsets du bloc entier)
        std::vector<float> inputCopy; // kNumInputChannels x inputFrames
        int inputFrames = 0;
        int capturedFrames = 0;
    };
}
