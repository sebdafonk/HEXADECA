#pragma once

#include "AudioBuffer.h"
#include "../Transport.h"

namespace decatrack::render
{
    // Ce que le banc de rendu fait tourner : aujourd'hui le générateur de test (TestToneGenerator),
    // plus tard le vrai moteur (voix, séquenceur, mixeur). Le processor du plugin appellera la même
    // interface, ce qui permet de valider hors ligne exactement ce qui tournera dans l'hôte.
    class RenderProcessor
    {
    public:
        virtual ~RenderProcessor() = default;

        // Hors du thread audio : allocations permises. Appelé avant tout process().
        virtual void prepare (double sampleRate, int maxBlockSize, int numOutputChannels) = 0;

        // Thread audio : zéro allocation, zéro verrou. Le transport a déjà reçu beginBlock() pour
        // ce bloc. output est remis à zéro par l'appelant ; le processor y ajoute son signal.
        // Canaux : bus b = canaux 2b et 2b + 1 (voir Constants.h : bus 0 = mix, 1..kNumTracks = pistes).
        virtual void process (Transport& transport, const AudioBlockView& output) noexcept = 0;

        // Thread audio, horloge interne, avant beginBlock : règle le tempo du transport (tempo par
        // pattern) et renvoie le nombre d'échantillons à traiter avec lui (au plus maxSamples).
        virtual int applyTempo (Transport& transport, int maxSamples) noexcept { (void) transport; return maxSamples; }

        // Thread audio, avant process (module 2.10) : entrée du prochain bloc (entrées A et B, autant
        // d'échantillons que la sortie ; pointeur nul : pas d'entrée). Valable jusqu'à la fin de
        // process, et distincte de la sortie. Sans appel : silence.
        virtual void setInput (const AudioBlockView& input) noexcept { (void) input; }
    };
}
