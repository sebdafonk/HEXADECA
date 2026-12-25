#pragma once

#include "Looper.h"
#include "../model/Params.h"
#include "../sample/SampleData.h"

#include <cstdint>

namespace decatrack::live
{
    // Touches d'un recorder. Record : enregistrer, ou finir l'enregistrement (les deux calés sur
    // QNT) ; la même touche avant la frontière annule. Stop : finit tout de suite. Clear : vide.
    enum class RecorderCommand : std::uint8_t
    {
        Record,
        Stop,
        Clear,
        Release, // touche REC relâchée (mode HOLD)
    };

    // Ce qu'un enregistrement prend au départ (réglages REC1 / REC2 de la part).
    struct RecorderSetup
    {
        model::InputSource input = model::InputSource::Stereo;
        int internalSource = 0;           // 0 : aucune, 1 : mix principal, 2.. : piste 1..kNumTracks
        std::int64_t lengthFrames = 0;    // <= 0 : jusqu'à l'arrêt ou au tampon plein
        std::int64_t fadeInFrames = 0;
        std::int64_t fadeOutFrames = 0;   // ajouté après la durée ou l'arrêt
        model::RecTrigMode mode = model::RecTrigMode::One2;
    };

    struct RecorderStatus
    {
        bool recording = false;
        bool armed = false;       // une action attend sa frontière
        bool filled = false;      // un son est jouable (ou le sera : enregistrement en cours)
        std::int64_t frames = 0;  // longueur enregistrée, ou déjà écrit
        std::int64_t target = 0;  // pendant l'enregistrement : durée prévue
    };

    // Recorder d'une piste (module 2.9) : enregistre l'entrée dans un tampon stéréo (LooperMemory),
    // que les machines Flex jouent par le slot kNumFlexSlots + piste, pendant ou après
    // l'enregistrement. Il part d'un trig d'enregistrement (start) ou d'une touche REC (command).
    //
    // Raccord : comme le looper, les kDeclickSeconds qui suivent la fin fondent le début du tampon
    // avec la suite de l'entrée (une boucle ne claque pas).
    // Thread audio : tout est noexcept, sans allocation.
    class Recorder
    {
    public:
        // Garde l'enregistrement fini (même tampon) ; un enregistrement en cours est arrêté là.
        void prepare (double sampleRate) noexcept;
        // left = data, right = data + capacity. Autre tampon : recorder vidé.
        void setBuffer (float* data, std::int64_t capacity) noexcept;

        // (Re)commence un enregistrement au prochain échantillon traité. Sans tampon : rien.
        void start (const RecorderSetup& setup) noexcept;
        void start (model::InputSource input, std::int64_t lengthFrames) noexcept { start ({ input, 0, lengthFrames }); }
        void stop() noexcept;  // finit l'enregistrement en cours (avec son fondu de sortie) ; annule l'action armée
        void clear() noexcept; // plus de nouvelle note ; celles en cours finissent sur leur son

        // Touche REC : setup vaut pour l'enregistrement qu'elle lance.
        void command (RecorderCommand command, const LoopClock& clock, model::LoopQuantize quantize,
                      const RecorderSetup& setup) noexcept;
        void command (RecorderCommand key, const LoopClock& clock, model::LoopQuantize quantize,
                      model::InputSource input, std::int64_t lengthFrames) noexcept
        {
            command (key, clock, quantize, RecorderSetup { input, 0, lengthFrames });
        }

        // Source interne de l'enregistrement en cours ou armé (0 : aucune).
        int internalSource() const noexcept;
        void transportMoved (const LoopClock& clock) noexcept; // départ ou saut : recale l'action armée
        void transportStopped() noexcept;                      // finit l'enregistrement, désarme

        // Applique l'action armée si sa frontière est atteinte à l'échantillon now (à un près :
        // arrondis du transport). Avant les trigs de cet instant, qui trouvent alors le recorder lancé.
        void applyDue (std::int64_t now) noexcept;
        // Écrit les numSamples échantillons à partir de firstSample : entrée et source interne
        // additionnées (nullptr : silence).
        // inA / inB : paire A B ; inC / inD : paire C D, lue si la source choisie est C ou D.
        void process (std::int64_t firstSample, const float* inA, const float* inB, int numSamples,
                      const float* internalLeft = nullptr, const float* internalRight = nullptr,
                      const float* inC = nullptr, const float* inD = nullptr) noexcept;

        bool isIdle() const noexcept { return ! isWriting() && action == Action::None; }
        // Le tampon change : enregistrement ou raccord.
        bool isWriting() const noexcept { return recording || seam < seamLength; }

        const sample::LiveBuffer& view() const noexcept { return live; }
        RecorderStatus status() const noexcept;

    private:
        enum class Action : std::uint8_t
        {
            None,
            Start,
            End,
        };

        void finish() noexcept;
        void startFadeOut() noexcept;
        std::int64_t boundary (const LoopClock& clock) const noexcept;

        double sampleRate = 48000.0;
        std::int64_t declickSamples = 96;
        float* buffer = nullptr;
        std::int64_t capacity = 0;
        sample::LiveBuffer live; // ce que lisent les voix

        bool recording = false;
        RecorderSetup current;
        std::int64_t target = 0;   // durée prévue
        std::int64_t fadeFrom = 0; // début du fondu de sortie (== target : aucun)
        std::int64_t recorded = 0; // trames écrites

        std::int64_t seam = 0;       // prochaine trame du raccord
        std::int64_t seamLength = 0; // >= : fini

        Action action = Action::None;
        std::int64_t actionAt = 0;
        model::LoopQuantize quant = model::LoopQuantize::Off;
        RecorderSetup armed;
    };
}
