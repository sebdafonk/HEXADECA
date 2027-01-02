// Les ports du Novation SL MkIII. Le port InControl est ouvert ici, à part de l'audio ; le clavier, lui, passe par les entrées
// MIDI de l'application, comme n'importe quel clavier. Tout se passe sur le thread de l'interface.
#pragma once
#include <decatrack/core/control/SlMkIII.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_events/juce_events.h>
#include <functional>
#include <optional>

namespace decatrack
{
class SlDevice final : private juce::MidiInputCallback, private juce::AsyncUpdater
{
public:
    enum class State { closed, notFound, busy, connected };

    ~SlDevice() override { close(); }

    std::function<void (const juce::MidiMessage&)> onMessage;
    /** Cherche le SL : l'ouvre s'il vient d'être branché, le ferme s'il a disparu. À appeler de temps en temps. */
    State poll (bool standalone);
    /** N'envoient que ce qui a changé. */
    void show (const sl::Frame&);
    void show (const sl::Screens&);
    void notice (const juce::String&);
    /** Tout renvoyer au prochain affichage : le SL vient peut-être de passer en mode InControl. */
    void resend (bool screensToo) { allLeds = true; if (screensToo) allScreens = true; }
    /** Éteint tout et libère le port. */
    void close();
    bool isOpen() const { return out != nullptr; }

private:
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;
    void handleAsyncUpdate() override;
    void send (const sl::Bytes&);

    std::unique_ptr<juce::MidiInput> in;
    std::unique_ptr<juce::MidiOutput> out;
    sl::Frame shown; bool allLeds = true;
    sl::Screens screens; bool allScreens = true;
    juce::String keysEnabledByUs;                              // l'entrée clavier cochée pour lui, à décocher en partant
    juce::CriticalSection lock; std::vector<juce::MidiMessage> queue;
};
} // namespace decatrack
