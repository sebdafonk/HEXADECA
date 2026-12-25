#pragma once

#include "GainRamp.h"
#include "MixTargets.h"
#include "MixerMeters.h"
#include "../Constants.h"
#include "../model/Project.h"
#include "../render/AudioBuffer.h"

#include <array>
#include <cstdint>

namespace decatrack::mix
{
    // Durée du lissage des gains (niveau, balance, mute, solo, routage, master) : rampe linéaire.
    inline constexpr double kMixRampSeconds = 0.020;

    // Mixeur kNumTracks pistes (module 1.4) : chaque piste stéréo (sortie de sa TrackVoice) passe
    // par sa tranche (mute / solo, niveau, balance), puis va au mix principal (bus 0, suivi du
    // master) et / ou à sa sortie séparée (bus trackOutputBus (t), avant ou après fader), et à la
    // sortie Cue (bus kCueOutputBus) si son bouton CUE est allumé (hors master, hors routage).
    //
    // Thread audio, par bloc : beginBlock (cibles lues dans le Project du bloc), puis pour chaque
    // morceau du bloc et chaque piste, addTrack (piste qui sonne) ou skipTrack (piste muette : ses
    // rampes avancent quand même), dans l'ordre du temps ; enfin endBlock (master et vu-mètres).
    // Chaque piste doit couvrir exactement le bloc entier. Zéro allocation, zéro verrou.
    //
    // Un bus absent (canal hors de la vue ou pointeur nul : sortie désactivée par l'hôte) est
    // simplement ignoré. Aux réglages par défaut, tous les gains valent exactement 1 : le signal
    // passe bit à bit (mêmes empreintes qu'avant le mixeur).
    class Mixer
    {
    public:
        // Hors du thread audio (ou avant le premier bloc). Le premier bloc suivant prend ses
        // réglages sans rampe.
        void prepare (double sampleRate) noexcept;

        // Thread audio : début de bloc.
        void beginBlock (const model::Project& project, std::uint32_t activeTrackOutputs,
                         std::uint32_t chainedTracks = 0) noexcept;
        void setTargets (const MixTargets& targets) noexcept;

        // Ajoute numFrames échantillons de la piste à la sortie, à partir de l'échantillon offset.
        // feedLeft / feedRight (module 2.10) : reçoivent l'envoi vers la piste suivante (écrasés).
        void addTrack (int track, const float* left, const float* right, int numFrames,
                       const render::AudioBlockView& output, int offset,
                       float* feedLeft = nullptr, float* feedRight = nullptr) noexcept;

        void skipTrack (int track, int numFrames) noexcept;

        // Fin de bloc : master sur le mix principal, publication des vu-mètres.
        void endBlock (const render::AudioBlockView& output) noexcept;

        int rampSamples() const noexcept { return rampLength; }
        MixerMeters& meters() noexcept { return meterValues; }

        // Gain courant (prochain échantillon) d'une piste vers le mix principal, côté gauche / droit.
        StereoGains mainGain (int track) const noexcept;
        StereoGains separateGain (int track) const noexcept;
        StereoGains cueGain (int track) const noexcept;
        float masterGain() const noexcept { return master.current(); }

    private:
        struct TrackState
        {
            GainRamp mainLeft, mainRight;
            GainRamp separateLeft, separateRight;
            GainRamp meterLeft, meterRight;
            GainRamp feedLeft, feedRight;
            GainRamp cueLeft, cueRight;
            float peakLeft = 0.0f;
            float peakRight = 0.0f;
        };

        static float* channelOrNull (const render::AudioBlockView& output, int channel) noexcept
        {
            return channel < output.numChannels ? output.channels[channel] : nullptr;
        }

        std::array<TrackState, kNumTracks> tracks {};
        GainRamp master;
        int rampLength = 960;
        bool snapToTargets = true;
        MixerMeters meterValues;
    };
}
