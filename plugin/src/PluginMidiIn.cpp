#include "MidiRemote.h"
#include "PluginEngine.h"

// Notes reçues : copiées avant que le tampon MIDI de l'hôte serve de sortie. Les notes attribuées à REC1..3 restent
// à MidiRemote (raccourcis de REC).
namespace decatrack
{
    void PluginEngine::captureMidi (const juce::MidiBuffer& midi, const MidiRemote& remote) noexcept
    {
        midiCopy.clear();

        for (const auto metadata : midi)
        {
            if (metadata.numBytes != 3)
                continue;

            if (remote.isReservedNote (metadata.data, metadata.numBytes)) // note d'une touche REC : ne joue rien
                continue;

            const auto type = metadata.data[0] & 0xF0;

            if (type == 0x80 || type == 0x90 || type == 0xB0)
                midiCopy.add (metadata.samplePosition, metadata.data[0], metadata.data[1], metadata.data[2]);
        }
    }
}
