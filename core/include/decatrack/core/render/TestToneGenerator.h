#pragma once

#include "RenderProcessor.h"
#include "../Constants.h"
#include "../model/Project.h"
#include "../seq/Sequencer.h"

#include <array>
#include <cstdint>

namespace decatrack::render
{
    struct TestToneSettings
    {
        int bank = 0;
        int pattern = 0;
        double toneSeconds = 0.08; // durée d'une note
        float amplitude = 0.5f;    // crête avant volume et panoramique
    };

    // Générateur de test déterministe, en attendant les voix du module 1.2.
    //
    // Joue le pattern (bank, pattern) d'un model::Project via seq::Sequencer (grille, échelle, swing,
    // polymétrie) : à chaque trig Sample, la piste démarre une note courte (onde quasi sinusoïdale à décroissance linéaire), sur le
    // bus de sa piste et sur le mix principal. Fréquence propre à chaque piste, décalée par le
    // p-lock Pitch (arrondi au demi-ton) ; volume et panoramique d'après la part et les p-locks.
    // Un trig Lock ne joue rien. Une note par piste : un nouveau trig coupe la précédente.
    //
    // La note démarre à la crête de l'onde : l'échantillon du trig vaut exactement
    // amplitude * volume * gain de panoramique, ce qui rend la position vérifiable à l'échantillon.
    //
    // Calcul en opérations IEEE de base (+, -, *, /, pas de sin ni de pow) : mêmes octets en Debug,
    // en Release et d'une machine à l'autre. Le Project est lu en const sur le thread audio : il
    // doit rester vivant et inchangé pendant le rendu.
    class TestToneGenerator final : public RenderProcessor, private seq::SequencerListener
    {
    public:
        explicit TestToneGenerator (const model::Project& project, TestToneSettings settings = {});

        void prepare (double sampleRate, int maxBlockSize, int numOutputChannels) override;
        void process (Transport& transport, const AudioBlockView& output) noexcept override;

        // Fréquence de base de la piste (avant p-lock Pitch).
        static double trackFrequency (int track) noexcept;

        // 2^(semitones / 12), sans pow : table des 12 demi-tons et puissances de 2 exactes.
        static double semitoneRatio (int semitones) noexcept;

        // Forme d'onde à la phase p (0..1) : approximation parabolique d'un sinus, crête à p = 0.25.
        static float waveform (double phase) noexcept;

        int notesStarted() const noexcept { return noteCount; }

    private:
        struct Voice
        {
            bool active = false;
            double phase = 0.0;
            double increment = 0.0;
            float level = 0.0f;         // amplitude * volume
            float gainLeft = 1.0f;
            float gainRight = 1.0f;
            std::int64_t remaining = 0; // échantillons restants
        };

        void onTrig (const seq::TrigEvent& event) noexcept override;
        void renderSegment (const AudioBlockView& output, int start, int end) noexcept;

        const model::Project& project;
        TestToneSettings settings;
        seq::Sequencer sequencer;
        const AudioBlockView* currentOutput = nullptr; // valable pendant process()
        int position = 0;
        double sampleRate = 48000.0;
        std::int64_t noteLength = 1;
        int noteCount = 0;
        std::array<Voice, kNumTracks> voices {};
    };
}
