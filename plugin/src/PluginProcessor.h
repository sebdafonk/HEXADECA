#pragma once

#include "MidiRemote.h"
#include "UserSettings.h"
#include "PluginEngine.h"

#include <decatrack/core/Transport.h>
#include <decatrack/core/render/Metronome.h>
#include <decatrack/core/rt/AudioThreadLog.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <string_view>
#include <utility>

namespace decatrack
{
    // État du transport vu par l'UI (copie lue depuis des atomiques, thread message).
    struct TransportDisplay
    {
        bool playing = false;
        bool hostTransport = false;      // true : le DAW lance et arrête la lecture
        bool hostTempo = false;          // true : le DAW impose aussi son tempo (Sync)
        double bpm = 120.0;
        std::int64_t tick = -1;          // dernier pas de la grille du séquenceur (du pattern), -1 à l'arrêt
        std::array<std::int64_t, kNumTracks> trackTicks {}; // idem par piste (vitesse propre), -1 à l'arrêt
        int pattern = 0;                 // pattern en cours (identifiant global, module 2.8)
        int chainPosition = 0;
        bool changePending = false;      // un autre pattern attend la fin de celui-ci
        int countInBars = 0;             // mesures restantes du pré-compte (2, 1) ; 0 : aucun
    };

    // Processor JUCE : fine couche entre l'hôte et le noyau (/core).
    // Déclare l'entrée stéréo et les bus de sortie (mix + une sortie par piste), fait tourner le transport et le
    // moteur du noyau (PluginEngine : séquenceur, voix, mixeur, sortie MIDI).
    class DecaTrackProcessor final : public juce::AudioProcessor,
                                     public juce::VST3ClientExtensions,
                                     private juce::Timer
    {
    public:
        DecaTrackProcessor();
        ~DecaTrackProcessor() override;

        void prepareToPlay (double sampleRate, int maximumExpectedSamplesPerBlock) override;
        void releaseResources() override;

        bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

        // VST3 : l'entrée est une entrée auxiliaire (sidechain), pas l'entrée d'un effet (module 2.10).
        juce::VST3ClientExtensions* getVST3ClientExtensions() override { return this; }
        bool getPluginHasMainInput() const override { return false; }
        void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
        using AudioProcessor::processBlock;

        juce::AudioProcessorEditor* createEditor() override;
        bool hasEditor() const override { return true; }

        const juce::String getName() const override { return JucePlugin_Name; }
        bool acceptsMidi() const override { return true; }
        bool producesMidi() const override { return true; }
        bool isMidiEffect() const override { return false; }
        double getTailLengthSeconds() const override { return 0.0; }

        int getNumPrograms() override { return 1; }
        int getCurrentProgram() override { return 0; }
        void setCurrentProgram (int) override {}
        const juce::String getProgramName (int) override { return {}; }
        void changeProgramName (int, const juce::String&) override {}

        void getStateInformation (juce::MemoryBlock& destData) override;
        void setStateInformation (const void* data, int sizeInBytes) override;

        // Largeur de l'éditeur, conservée tant que l'instance vit (thread message uniquement).
        int editorWidth = 0;

        // Horloge interne (standalone, hôte sans tempo, ou Sync désactivé). Appelables depuis n'importe quel thread.
        void setInternalPlaying (bool shouldPlay) noexcept { internalPlaying.store (shouldPlay); }
        void setInternalTempo (double bpm) noexcept { internalTempo.store (bpm); }
        TransportDisplay getTransportDisplay() const noexcept;
        bool playRequested() const noexcept { return internalPlaying.load(); } // aussi pendant le pré-compte

        // Métronome et pré-compte, réglages de la machine (thread message).
        bool metronomeOn() const noexcept { return metronomeEnabled.load(); }
        int countInLength() const noexcept { return countInSetting.load(); } // mesures
        void setMetronome (bool enabled);
        void setCountInLength (int bars);
        // Clavier MIDI, réglage de la machine (render::KeyboardSetup::channel). Thread message ;
        // l'éditeur le donne au moteur avec la piste et les pads affichés.
        int keyboardChannel() const noexcept { return keyboardChannelSetting; }
        void setKeyboardChannel (int channel);
        int autoChannel() const noexcept { return autoChannelSetting; } // KeyboardSetup::autoChannel
        void setAutoChannel (int channel);

        // Vu-mètres du mixeur (thread UI : takePeak, clipped, clearClip).
        mix::MixerMeters& getMeters() noexcept { return engine.meters(); }

        // Projet, samples, undo (hors audio). Après chaque changement, le tempo de l'horloge interne
        // et le réglage Sync suivent ceux du projet.
        PluginEngine& getEngine() noexcept { return engine; }

        template <typename EditFn>
        bool editProject (std::string_view label, EditFn&& fn, std::uint64_t mergeId = 0)
        {
            const bool changed = engine.edit (label, std::forward<EditFn> (fn), mergeId);
            projectChanged (changed);
            return changed;
        }

        bool undo() { const bool done = engine.undo(); projectChanged (done); return done; }
        bool redo() { const bool done = engine.redo(); projectChanged (done); return done; }

        void selectPattern (const model::PatternSelection& selection) { projectChanged (engine.select (selection)); }

        // Scènes (module 2.7). La position du crossfader est un paramètre de l'hôte (automation,
        // contrôleur MIDI assigné dans le DAW), 0 = scène A, 1 = scène B ; elle est gardée avec le
        // projet. Un glisser à l'écran = un geste d'automation, une suite de CC appris aussi.
        float getCrossfader() const noexcept { return crossfader->get(); }
        void beginCrossfaderGesture() { endMidiGesture(); uiGesture = true; crossfader->beginChangeGesture(); }
        void moveCrossfader (float position) { crossfader->setValueNotifyingHost (position); }
        void endCrossfaderGesture() { uiGesture = false; crossfader->endChangeGesture(); }
        void setSceneMute (int side, bool muted) { projectChanged (engine.setSceneMute (side, muted)); }

        // MIDI learn (thread message ; le crossfader est piloté même sans éditeur).
        MidiRemote& getMidiRemote() noexcept { return midiRemote; }

        // Touches REC1..3 (key 0..2) d'une piste : raccourcis clavier et notes MIDI. Pickup : le looper, sinon le
        // recorder. Relâchée : sans effet hors du mode HOLD. Thread message.
        void recKey (int track, bool looper, int key, bool pressed);
        // La piste que les notes MIDI de REC1..3 commandent : la piste choisie dans l'éditeur (la dernière publiée).
        void publishRecTrack (int track, bool looper) noexcept
        {
            recTrack.store (track, std::memory_order_relaxed);
            recTrackIsLooper.store (looper, std::memory_order_relaxed);
        }

        // Projets en fichier (module 2.12).
        void newProject (bool withDemoKit) { engine.newProject (withDemoKit); recallCrossfader(); projectChanged (true); }

        void adoptProject (model::Project project)
        {
            engine.adoptProject (std::move (project));
            recallCrossfader();
            relinkFromSampleFolders();
            storeSampleFolders();
            projectChanged (true);
        }

        model::LoadError openProject (const std::filesystem::path& file)
        {
            const auto error = engine.openProject (file);

            if (error == model::LoadError::None)
            {
                recallCrossfader();
                relinkFromSampleFolders();
            }

            projectChanged (error == model::LoadError::None);
            return error;
        }

        bool saveProject (const std::filesystem::path& file)
        {
            engine.setCrossfader (getCrossfader()); // même sans audio en cours
            storeSampleFolders();
            const bool saved = engine.saveProject (file);
            projectChanged (saved);
            return saved;
        }

        // Réglages de la machine : largeur de la fenêtre, dossiers de samples.
        UserSettings& getSettings() noexcept { return settings; }

        // Cherche les samples introuvables dans les dossiers des réglages. Renvoie le nombre retrouvé.
        int relinkFromSampleFolders();

        // Dossiers de samples : ceux du projet (enregistrés avec lui) et ceux de la machine.
        juce::StringArray sampleFolders();
        void addSampleFolder (const juce::String& folder);
        void removeSampleFolder (const juce::String& folder);
        void storeSampleFolders(); // le projet prend la liste complète

        int relinkSamples (const std::filesystem::path& folder)
        {
            const int count = engine.relinkSamples (folder);
            projectChanged (count > 0);
            return count;
        }

    private:
        static BusesProperties makeBusesProperties();
        bool readHostPosition (HostPosition&) const noexcept;
        void syncClockSettings()
        {
            internalTempo.store (engine.tempo());
            tempoSync.store (engine.tempoSync());
        }
        void recallCrossfader() { moveCrossfader (engine.project().crossfader); } // projet chargé

        // Après un changement du projet : réglages d'horloge, et l'hôte sait que l'état à sauver a changé.
        void projectChanged (bool changed)
        {
            syncClockSettings();

            if (changed)
                updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
        }
        void timerCallback() override;   // CC reçus ; à 5 Hz : housekeeping()
        void housekeeping();             // journal du thread audio, ramassage des projets rendus
        void moveCrossfaderFromMidi (float position);
        void endMidiGesture();

        // Thread audio uniquement (préparés dans prepareToPlay).
        Transport transport;
        PluginEngine engine;
        UserSettings settings;
        rt::AudioThreadLog audioLog { 512 };
        juce::AudioParameterFloat* crossfader = nullptr; // appartient au processor (addParameter)

        // Thread message.
        MidiRemote midiRemote;
        std::atomic<int> recTrack { 0 };
        std::atomic<bool> recTrackIsLooper { false };
        bool uiGesture = false;      // glisser du crossfader à l'écran en cours
        int midiGestureTicks = 0;    // > 0 : geste d'automation ouvert par des CC, en ticks restants
        int housekeepingTicks = 0;

        // UI -> audio.
        std::atomic<bool> internalPlaying { false };
        std::atomic<double> internalTempo { 120.0 };
        std::atomic<bool> tempoSync { true };
        std::atomic<bool> metronomeEnabled { false };
        std::atomic<int> countInSetting { 0 };
        int keyboardChannelSetting = 0;
        int autoChannelSetting = 0;

        Metronome metronome; // thread audio
        std::atomic<int> displayCountIn { 0 };

        // Audio -> UI.
        std::atomic<bool> displayPlaying { false };
        std::atomic<bool> displayHostClock { false };
        std::atomic<double> displayBpm { 120.0 };

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DecaTrackProcessor)
    };
}
