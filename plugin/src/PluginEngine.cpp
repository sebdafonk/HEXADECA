#include "PluginEngine.h"

#include <decatrack/core/mix/MixTargets.h>
#include <decatrack/core/render/DemoKit.h>
#include <decatrack/core/render/DemoProject.h>
#include <decatrack/core/session/PatternEditing.h>
#include <decatrack/core/session/SampleRelink.h>

#include <algorithm>
#include <filesystem>
#include <memory>
#include <system_error>

namespace decatrack
{
    namespace
    {
        // Nouveau projet : projet de démonstration, kit de démo dans les slots Flex 0..kNumTracks-1
        // (la session les charge d'après la liste des samples du projet).
        model::Project makeStartupProject()
        {
            auto project = render::makeDemoProject();
            project.name = "Demo";

            std::error_code error;
            const auto folder = std::filesystem::temp_directory_path (error) / "DecaTrack-demo-kit";
            const auto files = error ? std::vector<std::filesystem::path> {} : render::writeDemoKit (folder);

            for (int t = 0; t < static_cast<int> (files.size()); ++t)
                project.setFlexSample (t, session::utf8FromPath (files[static_cast<std::size_t> (t)]));

            if (files.empty())
                juce::Logger::writeToLog ("HEXADECA : kit de demo non ecrit, le projet commence sans son.");
            else
                render::useDemoKit (project, 0, 0);

            return project;
        }
    }

    PluginEngine::PluginEngine()
        : sampler (projects, samples),
          session (projects, samples, makeStartupProject())
    {
        channelIndex.fill (-1);
    }

    bool PluginEngine::select (const model::PatternSelection& selection)
    {
        const std::scoped_lock lock (sessionMutex);
        return session.select (selection);
    }

    bool PluginEngine::setSceneMute (int side, bool muted)
    {
        const std::scoped_lock lock (sessionMutex);
        return session.setSceneMute (side, muted);
    }

    bool PluginEngine::undo()
    {
        const std::scoped_lock lock (sessionMutex);
        const bool done = session.undo();
        reserveLoopers();
        return done;
    }

    bool PluginEngine::redo()
    {
        const std::scoped_lock lock (sessionMutex);
        const bool done = session.redo();
        reserveLoopers();
        return done;
    }

    std::string PluginEngine::undoLabel() const
    {
        const std::scoped_lock lock (sessionMutex);
        return std::string (session.getHistory().undoLabel());
    }

    std::string PluginEngine::redoLabel() const
    {
        const std::scoped_lock lock (sessionMutex);
        return std::string (session.getHistory().redoLabel());
    }

    model::Project PluginEngine::project() const
    {
        const std::scoped_lock lock (sessionMutex);
        return session.current();
    }

    std::uint64_t PluginEngine::revision() const
    {
        const std::scoped_lock lock (sessionMutex);
        return session.revision();
    }

    double PluginEngine::tempo() const
    {
        const std::scoped_lock lock (sessionMutex);
        return session.current().tempo;
    }

    bool PluginEngine::tempoSync() const
    {
        const std::scoped_lock lock (sessionMutex);
        return session.current().tempoSync;
    }

    std::vector<std::uint8_t> PluginEngine::saveState()
    {
        const std::scoped_lock lock (sessionMutex);
        session.setCrossfader (sampler.crossfaderPosition());
        return session.save();
    }

    model::LoadError PluginEngine::loadState (const void* data, int size)
    {
        if (data == nullptr || size <= 0)
            return model::LoadError::NotAProject;

        const std::scoped_lock lock (sessionMutex);
        const auto error = session.load ({ static_cast<const std::uint8_t*> (data), static_cast<std::size_t> (size) });
        reserveLoopers();

        if (error == model::LoadError::None)
            armOneShots (~0u); // autre projet : les one-shots repartent armés
        return error;
    }

    void PluginEngine::newProject (bool withDemoKit)
    {
        auto next = withDemoKit ? makeStartupProject() : model::Project {};
        const std::scoped_lock lock (sessionMutex);
        session.reset (std::move (next));
        reserveLoopers();
        armOneShots (~0u);
    }

    void PluginEngine::adoptProject (model::Project project)
    {
        const std::scoped_lock lock (sessionMutex);
        session.adopt (std::move (project));
        reserveLoopers();
        armOneShots (~0u);
    }

    model::LoadError PluginEngine::openProject (const std::filesystem::path& file)
    {
        const std::scoped_lock lock (sessionMutex);
        const auto error = session.openFile (file);
        reserveLoopers();

        if (error == model::LoadError::None)
            armOneShots (~0u);
        return error;
    }

    bool PluginEngine::saveProject (const std::filesystem::path& file)
    {
        const std::scoped_lock lock (sessionMutex);
        session.setCrossfader (sampler.crossfaderPosition());
        return session.saveFile (file);
    }

    std::filesystem::path PluginEngine::projectFile() const
    {
        const std::scoped_lock lock (sessionMutex);
        return session::pathFromUtf8 (session.projectFile());
    }

    bool PluginEngine::projectModified() const
    {
        const std::scoped_lock lock (sessionMutex);
        return session.modified();
    }

    int PluginEngine::missingSampleCount() const
    {
        const std::scoped_lock lock (sessionMutex);
        return static_cast<int> (session::missingSamples (session.current()).size());
    }

    void PluginEngine::retryFailedSamples()
    {
        const std::scoped_lock lock (sessionMutex);
        session.retryFailedSamples();
    }

    int PluginEngine::relinkSamples (const std::filesystem::path& folder)
    {
        const std::scoped_lock lock (sessionMutex);
        int count = 0;
        session.perform ("Locate samples",
                         [&] (model::Project& p) { count = session::relinkSamples (p, folder); });
        session.retryFailedSamples();
        return count;
    }

    void PluginEngine::collectGarbage()
    {
        const std::scoped_lock lock (sessionMutex);
        session.collectGarbage();
        samplePreview.collectGarbage();
    }

    void PluginEngine::prepare (double sampleRate, int maxBlockSize)
    {
        sampler.prepare (sampleRate, maxBlockSize, kNumOutputChannels);

        // Certains hôtes dépassent la taille annoncée : marge (au-delà, pas d'entrée pour ce bloc).
        inputFrames = std::max (maxBlockSize, 8192);
        inputCopy.assign (static_cast<std::size_t> (kNumInputChannels) * static_cast<std::size_t> (inputFrames), 0.0f);
        capturedFrames = 0;
        midiCopy.reserve();
        samplePreview.prepare (sampleRate);

        const std::scoped_lock lock (sessionMutex);
        reserveLoopers();
    }

    void PluginEngine::updateLayout (const juce::AudioProcessor& processor, bool standalone)
    {
        channelIndex.fill (-1);
        hostOutputs = 0;
        inputIndex = { -1, -1, -1, -1 };

        // Bus d'entrée « Input » (A B) puis « Input CD » (C D) ; mono : la même entrée des deux côtés.
        for (int pair = 0; pair < kNumInputPairs; ++pair)
        {
            const auto* input = processor.getBus (true, pair);

            if (input == nullptr || ! input->isEnabled() || input->getNumberOfChannels() <= 0)
                continue;

            const auto first = static_cast<std::size_t> (pair * kChannelsPerBus);
            inputIndex[first] = processor.getChannelIndexInProcessBlockBuffer (true, pair, 0);
            inputIndex[first + 1] = input->getNumberOfChannels() > 1 ? processor.getChannelIndexInProcessBlockBuffer (true, pair, 1)
                                                                     : inputIndex[first];
        }

        for (int bus = 0; bus < kNumOutputBuses; ++bus)
        {
            const auto* b = processor.getBus (false, bus);

            if (b == nullptr || ! b->isEnabled() || b->getNumberOfChannels() < kChannelsPerBus)
                continue;

            for (int c = 0; c < kChannelsPerBus; ++c)
                channelIndex[static_cast<std::size_t> (bus * kChannelsPerBus + c)] =
                    processor.getChannelIndexInProcessBlockBuffer (false, bus, c);

            if (bus != kMainOutputBus && bus != kCueOutputBus && ! standalone) // la Cue n'est pas la sortie d'une piste
                hostOutputs |= mix::trackOutputBit (bus - 1);
        }
    }

    void PluginEngine::captureInput (const juce::AudioBuffer<float>& buffer) noexcept
    {
        capturedFrames = 0;
        const int numSamples = buffer.getNumSamples();

        if ((inputIndex[0] < 0 && inputIndex[kChannelsPerBus] < 0) || numSamples > inputFrames)
            return;

        for (int c = 0; c < kNumInputChannels; ++c)
        {
            const int index = inputIndex[static_cast<std::size_t> (c)];
            float* const copy = inputCopy.data() + static_cast<std::size_t> (c) * static_cast<std::size_t> (inputFrames);

            if (index >= 0 && index < buffer.getNumChannels())
                juce::FloatVectorOperations::copy (copy, buffer.getReadPointer (index), numSamples);
            else
                juce::FloatVectorOperations::clear (copy, numSamples);
        }

        capturedFrames = numSamples;
    }

    void PluginEngine::renderPreview (juce::AudioBuffer<float>& buffer) noexcept
    {
        const int numChannels = buffer.getNumChannels();
        std::array<float*, kNumOutputChannels> pointers {};

        for (std::size_t c = 0; c < pointers.size(); ++c)
        {
            const int index = channelIndex[c];
            pointers[c] = index >= 0 && index < numChannels ? buffer.getWritePointer (index) : nullptr;
        }

        samplePreview.render ({ pointers.data(), kNumOutputChannels, buffer.getNumSamples() });
    }

    void PluginEngine::process (Transport& transport, juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi,
                                int start, int length) noexcept
    {
        const int numChannels = buffer.getNumChannels();

        for (std::size_t c = 0; c < channelPointers.size(); ++c)
        {
            const int index = channelIndex[c];
            channelPointers[c] = index >= 0 && index < numChannels ? buffer.getWritePointer (index) + start : nullptr;
        }

        const render::AudioBlockView view { channelPointers.data(), kNumOutputChannels, length };
        sampler.setActiveTrackOutputs (hostOutputs);

        if (capturedFrames == buffer.getNumSamples()) // entrée copiée pour tout le bloc
        {
            std::array<float*, kNumInputChannels> input {};

            for (int c = 0; c < kNumInputChannels; ++c)
                input[static_cast<std::size_t> (c)] = inputCopy.data()
                                                      + static_cast<std::size_t> (c) * static_cast<std::size_t> (inputFrames) + start;

            sampler.setInput ({ input.data(), kNumInputChannels, length });
        }

        if (start + length >= buffer.getNumSamples())
            capturedFrames = 0;

        for (const auto& event : midiCopy)
            if (event.offset >= start && event.offset < start + length)
                sampler.addMidiInput (event.offset - start, event.status, event.note, event.velocity);

        sampler.process (transport, view);
        const auto& sequencer = sampler.getSequencer();
        tick.store (sequencer.currentTick(), std::memory_order_relaxed);

        for (int t = 0; t < kNumTracks; ++t)
            trackTick[static_cast<std::size_t> (t)].store (sequencer.currentTrackTick (t), std::memory_order_relaxed);

        patternPlaying.store (sequencer.currentPatternId(), std::memory_order_relaxed);
        patternEntry.store (sequencer.chainPosition(), std::memory_order_relaxed);
        patternQueued.store (sequencer.changePending(), std::memory_order_relaxed);

        // MIDI : T1..T10 sur leur canal. Le MidiBuffer de l'hôte est préalloué par JUCE.
        for (const auto& event : sampler.midiOutput())
        {
            const juce::uint8 bytes[] { event.status, event.note, event.velocity };
            midi.addEvent (bytes, event.length(), start + event.offset);
        }
    }
}
