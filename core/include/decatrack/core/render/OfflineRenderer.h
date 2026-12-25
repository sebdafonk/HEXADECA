#pragma once

#include "AudioBuffer.h"
#include "RenderProcessor.h"
#include "../Constants.h"
#include "../Transport.h"

#include <cstdint>
#include <vector>

namespace decatrack::render
{
    struct RenderSettings
    {
        double sampleRate = 48000.0;
        int blockSize = 512;          // taille des blocs si blockSizes est vide
        std::vector<int> blockSizes;  // sinon : tailles utilisées en boucle (simule un hôte irrégulier)
        double seconds = 4.0;         // durée ; arrondie à l'échantillon le plus proche
        double bpm = 120.0;           // tempo de l'horloge interne du transport
        int numChannels = kNumTrackBusChannels; // sans le bus Cue ; kNumOutputChannels pour l'avoir
        const MultiChannelBuffer* input = nullptr; // entrée audio (module 2.10), silence au-delà
    };

    // Nombre exact d'échantillons rendus pour une durée donnée.
    std::int64_t samplesForDuration (double seconds, double sampleRate) noexcept;

    // Banc de test hors ligne : fait avancer le Transport par blocs et appelle le RenderProcessor
    // jusqu'à couvrir la durée demandée, comme le ferait un hôte. Le résultat (tous les canaux,
    // tous les échantillons) est gardé en mémoire, prêt à comparer ou à écrire en WAV.
    //
    // prepare() alloue tout (tampon de sortie compris) ; processNextBlock() n'alloue rien.
    // Le rendu est déterministe : mêmes réglages et même processor => mêmes octets.
    class OfflineRenderer
    {
    public:
        // Hors du thread audio. Remet le transport à zéro et prépare le processor.
        // Renvoie false si les réglages sont invalides (fréquence, taille de bloc, canaux).
        bool prepare (const RenderSettings& settings, RenderProcessor& processor);

        // Traite un bloc. Renvoie false quand tout est rendu (ou si prepare a échoué).
        bool processNextBlock() noexcept;

        // prepare + tous les blocs. Renvoie false si les réglages sont invalides.
        bool render (const RenderSettings& settings, RenderProcessor& processor);

        const MultiChannelBuffer& output() const noexcept { return buffer; }
        std::int64_t samplesRendered() const noexcept { return position; }
        std::int64_t totalSamples() const noexcept { return buffer.numFrames(); }
        int blocksProcessed() const noexcept { return blockCount; }
        double sampleRate() const noexcept { return rate; }

    private:
        int nextBlockLength() noexcept;

        RenderProcessor* target = nullptr;
        Transport transport;
        MultiChannelBuffer buffer;
        std::vector<float*> blockPointers;
        const MultiChannelBuffer* inputBuffer = nullptr;
        std::vector<float> inputScratch; // kNumInputChannels x bloc maximal
        std::vector<int> blockSizes;
        double rate = 48000.0;
        std::int64_t position = 0;
        int blockCount = 0;
    };
}
