#pragma once

#include "../mix/GainRamp.h"
#include "../model/Params.h"
#include "../voice/AdsrEnvelope.h"

#include <cstdint>

namespace decatrack::live
{
    // Ce qu'une piste sans sample traite (module 2.10).
    enum class LiveSource : std::uint8_t
    {
        None,     // machine Flex ou Static
        Input,    // Thru : entrée audio
        Neighbor, // sortie de la piste précédente
        Looper,   // Pickup
    };

    struct StereoLevels
    {
        float left = 1.0f;
        float right = 1.0f;
    };

    // Volume et Pan d'une piste sans sample : unité aux valeurs par défaut (le signal passe bit à
    // bit), gain = Volume / défaut, Pan en balance (seul le côté opposé baisse).
    StereoLevels liveLevels (float volume, float pan) noexcept;

    // Entrées lues par une piste (mono : la même des deux côtés). a et b sont les deux entrées de la paire
    // de la source (model::inputPair) : A et B, ou C et D.
    void selectInput (model::InputSource source, float a, float b, float& left, float& right) noexcept;

    // Porte et niveau d'une piste sans sample. La porte est soit ouverte en continu, soit pilotée
    // par les trigs (enveloppe ADSR, relâchée après le Gate) ; elle suit sa cible à 1 / durée
    // anti-clic par échantillon : ouverture, fermeture et retrigger sans clic. Changer de signal
    // (machine, réglage IN) ferme la porte, change, puis la rouvre.
    // Thread audio : noexcept, sans allocation.
    class LiveTrack
    {
    public:
        void prepare (double sampleRate) noexcept; // porte fermée, niveaux pris sans rampe ensuite

        // Source et mode de la porte, à partir du prochain échantillon. None : la porte se ferme.
        // snap : porte et niveaux pris tout de suite (premier bloc).
        void configure (LiveSource source, bool continuous, bool snap) noexcept;

        void setSelection (model::InputSource input) noexcept; // réglage IN (Thru)
        // Volume (model::inputGainFromUnit, lissé) de l'entrée choisie, et seconde entrée avec le sien.
        void setInputMix (float unitGain, model::InputSource second, float secondUnitGain) noexcept;
        void setLevels (float volume, float pan) noexcept;                      // Volume, Pan de la piste
        void setModulation (float volume, float pan, int rampSamples) noexcept; // LFO, ajoutés

        void trigger (const voice::AdsrEnvelope::Settings& settings, std::int64_t gateSamples) noexcept;
        void release() noexcept; // fin de la note de la porte (arrêt du transport)

        // Prend le signal et le réglage en attente si la porte est fermée. Avant process, qui lit
        // ensuite source().
        void settle() noexcept;

        // Ajoute la source (échantillons inA / inB, nullptr : silence) à left / right. Le réglage IN
        // ne vaut que pour Input : les autres sources sont déjà stéréo. inC / inD : la paire C D, pour
        // Input seulement. Renvoie le nombre d'échantillons traités : moins que numSamples quand la
        // porte vient de se fermer pour changer de signal (rappeler settle, puis process sur la suite).
        int process (const float* inA, const float* inB, const float* inC, const float* inD, float* left, float* right,
                     int numSamples) noexcept;
        int process (const float* inA, const float* inB, float* left, float* right, int numSamples) noexcept
        {
            return process (inA, inB, nullptr, nullptr, left, right, numSamples);
        }

        LiveSource source() const noexcept { return current; }
        // Réglage IN en vigueur (après settle).
        model::InputSource inputSelection() const noexcept { return selection; }
        // Sonne, et lit ce signal ou va le lire.
        bool uses (LiveSource wantedSource) const noexcept { return isSounding() && (current == wantedSource || next == wantedSource); }
        bool isSounding() const noexcept { return wanted || gate > 0.0; }
        double gateLevel() const noexcept { return gate; }

    private:
        void retarget (int rampSamples) noexcept;
        bool changing() const noexcept
        {
            return next != current
                   || (current == LiveSource::Input && (nextSelection != selection || nextSecond != second));
        }

        double sampleRate = 48000.0;
        std::int64_t declickSamples = 96;
        double step = 1.0 / 96.0;
        LiveSource current = LiveSource::None, next = LiveSource::None;
        model::InputSource selection = model::InputSource::Stereo, nextSelection = model::InputSource::Stereo;
        model::InputSource second = model::InputSource::None, nextSecond = model::InputSource::None; // seconde entrée
        float firstUnit = 0.5f, secondUnit = 0.5f;
        bool snapInputs = true;
        mix::GainRamp inputGain, secondGain;
        bool wanted = false, continuous = true;
        double gate = 0.0;
        voice::AdsrEnvelope envelope;
        std::int64_t gateRemaining = -1;
        float volume = 0.0f, pan = 0.0f, modVolume = 0.0f, modPan = 0.0f;
        bool snapLevels = true;
        mix::GainRamp levelLeft, levelRight;
    };
}
