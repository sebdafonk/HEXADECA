// Les ports du Novation SL MkIII : voir SlDevice.h.
#include "SlDevice.h"

#include <juce_audio_utils/juce_audio_utils.h> // avant la fenêtre autonome

#if JucePlugin_Build_Standalone
 #include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#endif

namespace decatrack
{
namespace
{
std::string ascii (const juce::String& s)
{
    std::string out;
    for (auto p = s.getCharPointer(); ! p.isEmpty();)
    {
        const auto c = p.getAndAdvance();
        out += c < 127 ? (char) c : c == 0x2212 || c == 0x2014 ? '-' : c == 0xb7 || c == 0x2026 ? '.' : '?';
    }
    return out;
}
}

SlDevice::State SlDevice::poll (bool standalone)
{
    auto find = [] (const juce::Array<juce::MidiDeviceInfo>& list, bool (*is) (const std::string&))
    {
        for (auto& d : list) if (is (d.name.toStdString())) return d;
        return juce::MidiDeviceInfo();
    };
    const auto inInfo = find (juce::MidiInput::getAvailableDevices(), sl::isControlPort), outInfo = find (juce::MidiOutput::getAvailableDevices(), sl::isControlPort);
    if (inInfo.identifier.isEmpty() || outInfo.identifier.isEmpty()) { close(); return State::notFound; }

   #if JucePlugin_Build_Standalone
    if (auto* holder = standalone ? juce::StandalonePluginHolder::getInstance() : nullptr)
    {
        // Le port des commandes ne doit pas jouer de notes ; celui du clavier, si.
        auto& devices = holder->deviceManager;
        if (devices.isMidiInputDeviceEnabled (inInfo.identifier)) devices.setMidiInputDeviceEnabled (inInfo.identifier, false);
        if (devices.getDefaultMidiOutputIdentifier() == outInfo.identifier) devices.setDefaultMidiOutputDevice ({});
        const auto keys = find (juce::MidiInput::getAvailableDevices(), sl::isKeysPort);
        if (keys.identifier.isNotEmpty() && ! devices.isMidiInputDeviceEnabled (keys.identifier))
        {
            devices.setMidiInputDeviceEnabled (keys.identifier, true); keysEnabledByUs = keys.identifier;
        }
    }
   #else
    juce::ignoreUnused (standalone);
   #endif

    if (in != nullptr && out != nullptr) return State::connected;
    auto newOut = juce::MidiOutput::openDevice (outInfo.identifier);
    auto newIn = juce::MidiInput::openDevice (inInfo.identifier, this);
    if (newOut == nullptr || newIn == nullptr) return State::busy;
    out = std::move (newOut); in = std::move (newIn); allLeds = allScreens = true;
    in->start();
    return State::connected;
}

void SlDevice::send (const sl::Bytes& m) { out->sendMessageNow (juce::MidiMessage::createSysExMessage (m.data(), (int) m.size())); }

void SlDevice::show (const sl::Frame& frame)
{
    if (out == nullptr) return;
    const auto m = sl::ledMessages (frame, shown, allLeds);
    for (const auto& x : m.sysex) send (x);
    for (const auto& x : m.cc) out->sendMessageNow (juce::MidiMessage (x[0], x[1], x[2]));
    shown = frame; allLeds = false;
}

void SlDevice::show (const sl::Screens& wanted)
{
    if (out == nullptr) return;
    if (allScreens) send (sl::layoutMessage (true));
    for (const auto& m : sl::screenMessages (wanted, screens, allScreens)) send (m);
    screens = wanted; allScreens = false;
}

void SlDevice::notice (const juce::String& text) { if (out != nullptr) send (sl::noticeMessage (ascii (text))); }

void SlDevice::close()
{
    if (in != nullptr) { in->stop(); in.reset(); }
    cancelPendingUpdate();
    { const juce::ScopedLock sl_ (lock); queue.clear(); }
    if (out != nullptr)
    {
        allLeds = true; show (sl::Frame {});
        send (sl::layoutMessage (false));
        out.reset();
    }
   #if JucePlugin_Build_Standalone
    if (keysEnabledByUs.isNotEmpty())
        if (auto* holder = juce::StandalonePluginHolder::getInstance()) holder->deviceManager.setMidiInputDeviceEnabled (keysEnabledByUs, false);
   #endif
    keysEnabledByUs.clear();
    allLeds = allScreens = true;
}

void SlDevice::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m)
{
    if (! m.isNoteOnOrOff() && ! m.isController()) return;
    { const juce::ScopedLock sl_ (lock); queue.push_back (m); }
    triggerAsyncUpdate();
}

void SlDevice::handleAsyncUpdate()
{
    std::vector<juce::MidiMessage> list;
    { const juce::ScopedLock sl_ (lock); list.swap (queue); }
    for (auto& m : list) if (onMessage != nullptr) onMessage (m);
}
} // namespace decatrack
