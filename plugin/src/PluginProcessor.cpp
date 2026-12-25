#include "PluginProcessor.h"

#include <decatrack/core/session/PatternEditing.h>
#include "PluginEditor.h"

#include <decatrack/core/Constants.h>

namespace decatrack
{
    namespace
    {
        constexpr int kTimerHz = 50;             // réactivité des contrôleurs MIDI
        constexpr int kHousekeepingTicks = kTimerHz / 5;
        constexpr int kGestureTicks = kTimerHz / 2; // silence qui termine un geste d'automation
    }

    DecaTrackProcessor::BusesProperties DecaTrackProcessor::makeBusesProperties()
    {
        // Bus 0 : mix principal (toujours actif). Bus 1..kNumTracks : sorties séparées, puis la
        // sortie Cue (pré-écoute), inactives par défaut ; l'hôte les active à la demande. Une entrée stéréo (A, B) pour les
        // machines Thru et Pickup (module 2.10), déclarée « sidechain » en VST3, puis une seconde (C, D), inactive par défaut.
        auto props = BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                      .withInput ("Input CD", juce::AudioChannelSet::stereo(), false)
                                      .withOutput ("Main", juce::AudioChannelSet::stereo(), true);

        for (int track = 0; track < kNumTracks; ++track)
            props = props.withOutput ("T" + juce::String (track + 1), juce::AudioChannelSet::stereo(), false);

        return props.withOutput ("Cue", juce::AudioChannelSet::stereo(), false);
    }

    DecaTrackProcessor::DecaTrackProcessor()
        : AudioProcessor (makeBusesProperties())
    {
        metronomeEnabled.store (settings.metronome());
        countInSetting.store (settings.countInBars());
        keyboardChannelSetting = settings.keyboardChannel();
        autoChannelSetting = settings.autoChannel();
        engine.setKeyboard ({ keyboardChannelSetting, 0, render::KeyboardAction::Chrom, 0,
                              autoChannelSetting }); // fenêtre fermée : CHROM sur T1
        jassert (getBusCount (false) == kNumOutputBuses);
        jassert (getBusCount (true) == kNumInputPairs);

        // En standalone, aucun hôte n'active les sorties séparées : on expose les 24 canaux
        // pour pouvoir router T1..T10 et Cue vers des sorties physiques (ASIO).
        if (wrapperType == wrapperType_Standalone)
            enableAllBuses();

        addParameter (crossfader = new juce::AudioParameterFloat (juce::ParameterID { "crossfader", 1 }, "Crossfader",
                                                                  juce::NormalisableRange<float> (0.0f, 1.0f), 0.0f));
        engine.preview().setLevelDb (settings.previewLevel());
        engine.preview().setCue (settings.previewCue());
        syncClockSettings();
        startTimerHz (kTimerHz);
    }

    DecaTrackProcessor::~DecaTrackProcessor()
    {
        stopTimer();
        endMidiGesture();
        housekeeping();
    }

    void DecaTrackProcessor::prepareToPlay (double sampleRate, int maximumExpectedSamplesPerBlock)
    {
        // Les allocations (pools, buffers) se font ici, jamais dans processBlock. L'hôte rappelle
        // prepareToPlay après un changement de disposition des bus : on la relit ici.
        transport.prepare (sampleRate);
        metronome.prepare (sampleRate);
        engine.prepare (sampleRate, maximumExpectedSamplesPerBlock);
        engine.updateLayout (*this, wrapperType == wrapperType_Standalone);
    }

    void DecaTrackProcessor::releaseResources() {}

    bool DecaTrackProcessor::readHostPosition (HostPosition& out) const noexcept
    {
        // Le standalone de JUCE fournit une tête de lecture sans tempo ni lecture : horloge interne.
        if (wrapperType == wrapperType_Standalone)
            return false;

        const auto* hostPlayHead = getPlayHead();
        if (hostPlayHead == nullptr)
            return false;

        const auto position = hostPlayHead->getPosition();
        if (! position.hasValue())
            return false;

        const auto bpm = position->getBpm();
        if (! bpm.hasValue())
            return false;

        out.bpm = *bpm;
        out.isPlaying = position->getIsPlaying();

        if (const auto ppq = position->getPpqPosition())
        {
            out.hasPpq = true;
            out.ppqPosition = *ppq;
        }

        if (const auto sig = position->getTimeSignature())
        {
            out.timeSigNumerator = sig->numerator;
            out.timeSigDenominator = sig->denominator;
        }

        return true;
    }

    TransportDisplay DecaTrackProcessor::getTransportDisplay() const noexcept
    {
        TransportDisplay d;
        d.playing = displayPlaying.load (std::memory_order_relaxed);
        d.hostTransport = displayHostClock.load (std::memory_order_relaxed);
        d.hostTempo = d.hostTransport && tempoSync.load (std::memory_order_relaxed); // même audio au repos
        d.bpm = displayBpm.load (std::memory_order_relaxed);
        d.countInBars = displayCountIn.load (std::memory_order_relaxed);
        d.tick = engine.currentTick();

        for (int t = 0; t < kNumTracks; ++t)
            d.trackTicks[static_cast<std::size_t> (t)] = engine.currentTrackTick (t);

        d.pattern = engine.currentPattern();
        d.chainPosition = engine.chainPosition();
        d.changePending = engine.changePending();
        return d;
    }

    void DecaTrackProcessor::timerCallback()
    {
        midiRemote.dispatch ([this] (float position) { moveCrossfaderFromMidi (position); });
        midiRemote.dispatchNotes ([this] (int key, bool pressed)
        {
            recKey (recTrack.load (std::memory_order_relaxed), recTrackIsLooper.load (std::memory_order_relaxed), key, pressed);
        });

        if (midiGestureTicks > 0 && --midiGestureTicks == 0)
            crossfader->endChangeGesture();

        if (++housekeepingTicks >= kHousekeepingTicks)
        {
            housekeepingTicks = 0;
            housekeeping();
        }
    }

    void DecaTrackProcessor::recKey (int track, bool looper, int key, bool pressed)
    {
        if (track < 0 || track >= kNumTracks || key < 0 || key >= control::kNumRecTargets)
            return;

        if (! pressed) // seul REC1 a un effet au relâchement (TRIG = HOLD), le noyau ignore les autres modes
        {
            if (key == 0)
            {
                if (looper)
                    engine.looperCommand (track, live::LooperCommand::Release);
                else
                    engine.recorderCommand (track, live::RecorderCommand::Release);
            }

            return;
        }

        constexpr live::LooperCommand kLooper[] = { live::LooperCommand::Record, live::LooperCommand::Stop,
                                                    live::LooperCommand::Clear };
        constexpr live::RecorderCommand kRecorder[] = { live::RecorderCommand::Record, live::RecorderCommand::Stop,
                                                        live::RecorderCommand::Clear };

        if (looper)
            engine.looperCommand (track, kLooper[key]);
        else
            engine.recorderCommand (track, kRecorder[key]);
    }

    void DecaTrackProcessor::moveCrossfaderFromMidi (float position)
    {
        if (! uiGesture) // pendant un glisser à l'écran, son geste suffit
        {
            if (midiGestureTicks == 0)
                crossfader->beginChangeGesture();

            midiGestureTicks = kGestureTicks;
        }

        moveCrossfader (position);
    }

    void DecaTrackProcessor::endMidiGesture()
    {
        if (midiGestureTicks > 0)
        {
            midiGestureTicks = 0;
            crossfader->endChangeGesture();
        }
    }

    void DecaTrackProcessor::housekeeping()
    {
        audioLog.drain ([] (const rt::LogEntry& entry)
        {
            juce::Logger::writeToLog ("[audio] " + juce::String (rt::formatLogEntry (entry)));
        });

        engine.collectGarbage();
    }

    bool DecaTrackProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
    {
        // Entrées (A B, puis C D) coupées, mono (la même des deux côtés) ou stéréo.
        if (layouts.inputBuses.size() != kNumInputPairs)
            return false;

        for (const auto& input : layouts.inputBuses)
            if (! input.isDisabled() && input != juce::AudioChannelSet::mono() && input != juce::AudioChannelSet::stereo())
                return false;

        if (layouts.outputBuses.size() != kNumOutputBuses)
            return false;

        if (layouts.outputBuses[kMainOutputBus] != juce::AudioChannelSet::stereo())
            return false;

        for (int track = 0; track < kNumTracks; ++track)
        {
            const auto& set = layouts.outputBuses[trackOutputBus (track)];

            if (! set.isDisabled() && set != juce::AudioChannelSet::stereo())
                return false;
        }

        const auto& cue = layouts.outputBuses[kCueOutputBus];
        return cue.isDisabled() || cue == juce::AudioChannelSet::stereo();
    }

    void DecaTrackProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
    {
        juce::ScopedNoDenormals noDenormals;

        // Transport : on suit le DAW s'il donne un tempo, sinon l'horloge interne. Sync désactivé : le DAW
        // lance et arrête toujours, le tempo est celui du projet (Transport::selectClock).
        HostPosition host;
        const bool hasHost = readHostPosition (host);
        const bool sync = tempoSync.load (std::memory_order_relaxed);

        const bool wantPlay = internalPlaying.load (std::memory_order_relaxed);
        metronome.setEnabled (metronomeEnabled.load (std::memory_order_relaxed));
        metronome.setCountInBars (countInSetting.load (std::memory_order_relaxed));

        // MIDI entrant, lu avant de vider le buffer : CC (MIDI learn) et notes (pistes en MIDI IN).
        // Le buffer sert ensuite de sortie MIDI (T1..T10 sur les canaux 1..10). Le moteur ajoute son signal aux
        // canaux remis à zéro.
        midiRemote.capture (midi);
        engine.captureMidi (midi, midiRemote);
        engine.captureInput (buffer); // l'entrée partage les canaux des sorties
        buffer.clear();
        midi.clear();
        engine.setCrossfader (crossfader->get());

        // En une fois, sauf sur l'horloge interne avec un tempo par pattern : coupé à la frontière.
        const int total = buffer.getNumSamples();
        int done = 0;

        do
        {
            int length = total - done;
            transport.setInternalTempo (internalTempo.load (std::memory_order_relaxed));

            // Pré-compte (horloge interne) : le transport reste arrêté jusqu'à sa fin, à l'échantillon.
            const int counting = metronome.countIn (wantPlay && ! hasHost, transport.getBpm(), length);

            if (counting > 0)
                length = counting;

            const auto* clock = transport.selectClock (hasHost ? &host : nullptr, sync, wantPlay && counting == 0);

            if (clock == nullptr)
                length = engine.applyTempo (transport, length);

            transport.beginBlock (clock, length);

            if (transport.justStarted())
                audioLog.log ("lecture : {} BPM, position {} noires", transport.getBpm(), transport.getBlockStartPpq());
            else if (transport.justStopped())
                audioLog.log ("arret");
            else if (transport.jumped())
                audioLog.log ("saut de position : {} noires", transport.getBlockStartPpq());

            engine.process (transport, buffer, midi, done, length);

            if (! isNonRealtime() && buffer.getNumChannels() >= 2) // jamais dans un export
                metronome.render (transport, buffer.getWritePointer (0, done), buffer.getWritePointer (1, done), length);
            done += length;
        }
        while (done < total);

        if (! isNonRealtime()) // pré-écoute d'un sample : jamais dans un export
            engine.renderPreview (buffer);

        // Le pas joué vient du séquenceur (PluginEngine::currentTick) : la grille du transport ne
        // doit être lue que par lui (une grille par lecteur).
        displayPlaying.store (transport.isPlaying(), std::memory_order_relaxed);
        displayHostClock.store (hasHost, std::memory_order_relaxed);
        displayBpm.store (transport.getBpm(), std::memory_order_relaxed);
        displayCountIn.store (metronome.countInBarsLeft(), std::memory_order_relaxed);
    }

    void DecaTrackProcessor::setMetronome (bool enabled)
    {
        metronomeEnabled.store (enabled);
        settings.setMetronome (enabled);
    }

    void DecaTrackProcessor::setCountInLength (int bars)
    {
        countInSetting.store (bars);
        settings.setCountInBars (bars);
    }

    void DecaTrackProcessor::setKeyboardChannel (int channel)
    {
        keyboardChannelSetting = channel;
        settings.setKeyboardChannel (channel);
    }

    void DecaTrackProcessor::setAutoChannel (int channel)
    {
        autoChannelSetting = channel;
        settings.setAutoChannel (channel);
    }

    juce::AudioProcessorEditor* DecaTrackProcessor::createEditor()
    {
        return new DecaTrackEditor (*this);
    }

    void DecaTrackProcessor::getStateInformation (juce::MemoryBlock& destData)
    {
        // Le projet complet (format DTPJ versionné, liste des samples comprise).
        engine.setCrossfader (getCrossfader());
        const auto bytes = engine.saveState();
        destData.replaceAll (bytes.data(), bytes.size());
    }

    void DecaTrackProcessor::setStateInformation (const void* data, int sizeInBytes)
    {
        const auto error = engine.loadState (data, sizeInBytes);

        if (error != model::LoadError::None)
            juce::Logger::writeToLog ("HEXADECA : etat de l'hote illisible (" + juce::String ((int) error)
                                      + "), projet courant garde.");
        else
        {
            recallCrossfader();
            relinkFromSampleFolders();
        }

        syncClockSettings();
    }

    juce::StringArray DecaTrackProcessor::sampleFolders()
    {
        juce::StringArray folders;

        for (const auto& folder : engine.project().sampleFolders)
            folders.addIfNotAlreadyThere (juce::String::fromUTF8 (folder.c_str()), true);

        for (const auto& folder : settings.sampleFolders())
            folders.addIfNotAlreadyThere (folder, true);

        return folders;
    }

    void DecaTrackProcessor::storeSampleFolders()
    {
        std::vector<std::string> folders;

        for (const auto& folder : sampleFolders())
            folders.push_back (folder.toStdString()); // UTF-8

        if (folders != engine.project().sampleFolders)
            editProject ("Sample folders", [&] (model::Project& p) { p.sampleFolders = folders; });
    }

    void DecaTrackProcessor::addSampleFolder (const juce::String& folder)
    {
        settings.addSampleFolder (folder);
        storeSampleFolders();
    }

    void DecaTrackProcessor::removeSampleFolder (const juce::String& folder)
    {
        settings.removeSampleFolder (folder);
        editProject ("Sample folders", [&] (model::Project& p)
        {
            std::erase_if (p.sampleFolders, [&] (const std::string& f) { return juce::String::fromUTF8 (f.c_str()).equalsIgnoreCase (folder); });
        });
    }

    int DecaTrackProcessor::relinkFromSampleFolders()
    {
        int count = 0;

        for (const auto& folder : sampleFolders())
        {
            if (engine.missingSampleCount() == 0)
                break;

            count += relinkSamples (session::pathFromUtf8 (folder.toStdString()));
        }

        return count;
    }
}

// Point d'entrée exigé par JUCE.
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new decatrack::DecaTrackProcessor();
}
