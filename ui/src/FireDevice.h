// Le port MIDI de l'Akai Fire : ouvert à part de l'audio, et vers lui seul. Tout se passe sur le thread de l'interface.
#pragma once
#include <decatrack/core/control/Fire.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_events/juce_events.h>
#include <functional>
#include <optional>

namespace decatrack
{
class FireDevice final : private juce::MidiInputCallback, private juce::AsyncUpdater
{
public:
    enum class State { closed, notFound, busy, connected };

    ~FireDevice() override { close(); }

    std::function<void (const juce::MidiMessage&)> onMessage;     // notes des pads et des boutons, encodeurs
    /** Cherche le Fire : l'ouvre s'il vient d'être branché, le ferme s'il a disparu. À appeler de temps en temps. */
    State poll (bool standalone);
    /** N'envoie que les pads qui ont changé. */
    void show (const fire::Frame&);
    void show (const fire::Screen&);
    /** Les voyants des boutons ; envoyés seulement quand ils changent. */
    void lights (const fire::Lamps&);
    /** Éteint les pads et libère le port. */
    void close();
    bool isOpen() const { return out != nullptr; }

private:
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;
    void handleAsyncUpdate() override;

    std::unique_ptr<juce::MidiInput> in;
    std::unique_ptr<juce::MidiOutput> out;
    fire::Frame shown {}; bool full = true;                       // full : tout renvoyer
    fire::Screen screen; bool screenFull = true;
    std::optional<fire::Lamps> lit;                               // dernier état envoyé aux voyants ; vide : à renvoyer
    juce::CriticalSection lock; std::vector<juce::MidiMessage> queue;
};
} // namespace decatrack
