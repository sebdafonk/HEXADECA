#include "FireDevice.h"

#include <juce_audio_utils/juce_audio_utils.h> // avant la fenêtre autonome

#if JucePlugin_Build_Standalone
 #include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#endif

namespace decatrack
{
FireDevice::State FireDevice::poll (bool standalone)
{
    auto find = [] (const juce::Array<juce::MidiDeviceInfo>& list)
    {
        for (auto& d : list) if (fire::isFirePort (d.name.toStdString())) return d;
        return juce::MidiDeviceInfo();
    };
    const auto inInfo = find (juce::MidiInput::getAvailableDevices()), outInfo = find (juce::MidiOutput::getAvailableDevices());
    if (inInfo.identifier.isEmpty() || outInfo.identifier.isEmpty()) { close(); return State::notFound; }

   #if JucePlugin_Build_Standalone
    // Coché aussi dans les réglages audio, le Fire jouerait Synth 1 à chaque pad, ou recevrait les pistes MIDI ;
    // sous Windows son port serait en plus déjà pris.
    if (auto* holder = standalone ? juce::StandalonePluginHolder::getInstance() : nullptr)
    {
        auto& devices = holder->deviceManager;
        if (devices.isMidiInputDeviceEnabled (inInfo.identifier)) devices.setMidiInputDeviceEnabled (inInfo.identifier, false);
        if (devices.getDefaultMidiOutputIdentifier() == outInfo.identifier) devices.setDefaultMidiOutputDevice ({});
    }
   #else
    juce::ignoreUnused (standalone);
   #endif

    if (in != nullptr && out != nullptr) return State::connected;
    auto newOut = juce::MidiOutput::openDevice (outInfo.identifier);
    auto newIn = juce::MidiInput::openDevice (inInfo.identifier, this);
    if (newOut == nullptr || newIn == nullptr) return State::busy;
    out = std::move (newOut); in = std::move (newIn); full = screenFull = true; lit.reset();
    in->start();
    return State::connected;
}

void FireDevice::show (const fire::Frame& frame)
{
    if (out == nullptr) return;
    const auto m = fire::padMessage (frame, shown, full);
    if (m.empty()) return;
    out->sendMessageNow (juce::MidiMessage::createSysExMessage (m.data(), (int) m.size()));
    shown = frame; full = false;
}

void FireDevice::show (const fire::Screen& s)
{
    if (out == nullptr || (! screenFull && s == screen)) return;
    const auto m = fire::screenMessage (s);
    out->sendMessageNow (juce::MidiMessage::createSysExMessage (m.data(), (int) m.size()));
    screen = s; screenFull = false;
}

void FireDevice::lights (const fire::Lamps& lamps)
{
    if (out == nullptr || lit == lamps) return;
    for (const auto& m : fire::lampMessages (lamps)) out->sendMessageNow (juce::MidiMessage (m[0], m[1], m[2]));
    lit = lamps;
}

void FireDevice::close()
{
    if (in != nullptr) { in->stop(); in.reset(); }
    cancelPendingUpdate();
    { const juce::ScopedLock sl (lock); queue.clear(); }
    if (out != nullptr)
    {
        full = screenFull = true; show (fire::Frame {}); show (fire::Screen {});
        for (const auto& m : fire::lampMessages ({}, true)) out->sendMessageNow (juce::MidiMessage (m[0], m[1], m[2]));
        out.reset();
    }
    full = screenFull = true;
}

void FireDevice::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m)
{
    if (! m.isNoteOnOrOff() && ! m.isController()) return;
    { const juce::ScopedLock sl (lock); queue.push_back (m); }
    triggerAsyncUpdate();
}

void FireDevice::handleAsyncUpdate()
{
    std::vector<juce::MidiMessage> list;
    { const juce::ScopedLock sl (lock); list.swap (queue); }
    for (auto& m : list) if (onMessage != nullptr) onMessage (m);
}
} // namespace decatrack
