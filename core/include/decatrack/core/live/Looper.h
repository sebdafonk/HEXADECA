#pragma once

#include "LiveTrack.h"
#include "../model/Params.h"

#include <cstdint>

namespace decatrack::live
{
    // Durée maximale d'une boucle de Pickup.
    inline constexpr double kMaxLoopSeconds = 60.0;

    enum class LooperState : std::uint8_t
    {
        Empty,
        Recording,
        Playing,
        Overdubbing,
        Stopped,
        Replacing, // l'entrée remplace la boucle
    };

    // Touches du looper. Record (REC1) : enregistrer, puis overdub <-> remplacement ; sur une boucle
    // arrêtée, en enregistre une nouvelle. Stop (REC2, « play ») : finit l'enregistrement ou
    // l'overdub en gardant la lecture, sinon arrête ou relance. Clear : vide. Release : REC1 relâché
    // (mode HOLD). Double : la boucle deux fois de suite.
    enum class LooperCommand : std::uint8_t
    {
        Record,
        Stop,
        Clear,
        Release,
        Double,
    };

    // Réglages de la piste (paramètres de part).
    struct LooperSettings
    {
        model::LoopQuantize quantize = model::LoopQuantize::Pattern;
        model::MonitorMode monitor = model::MonitorMode::Auto;
        model::InputSource input = model::InputSource::Stereo;
        float feedback = 1.0f;         // GAIN : part de la boucle gardée à chaque passage d'overdub
        model::RecTrigMode mode = model::RecTrigMode::One2;
        double lengthQuarters = 0.0;   // RLEN en noires ; 0 : MAX
        std::int64_t fadeInFrames = 0;
        std::int64_t fadeOutFrames = 0; // pris sur la suite de l'entrée et ajouté au début de la boucle
        float monitorLevel = 1.0f;
        model::LoopQuantize playQuantize = model::LoopQuantize::Pattern; // QPL : lecture / arrêt
        model::LoopDirectionMode direction = model::LoopDirectionMode::Forward;
        double pitchRatio = 1.0;       // PTCH ; l'overdub demande 1
        bool gainOnly = false;         // OP = GAIN : aucune entrée écrite
        int lengthShift = 0;           // LEN d'un esclave : 2^n fois la boucle maître
    };

    // Boucle maître vue par un looper esclave (la première enregistrée).
    struct LoopMaster
    {
        bool present = false;
        bool synced = false;
        double startQuarters = 0.0;
        double quarters = 0.0;
        std::int64_t frames = 0;
    };

    // Position musicale vue par le looper. ppq = ancre + échantillons / échantillons par noire
    // quand le transport tourne (figée sinon) : indépendante de la taille des blocs.
    struct LoopClock
    {
        std::int64_t sample = 0; // échantillon absolu du prochain échantillon traité
        bool playing = false;
        double anchorPpq = 0.0;
        std::int64_t anchorSample = 0;
        double samplesPerQuarter = 24000.0;
        double patternQuarters = 4.0; // longueur du pattern en cours, en noires
        double patternStartQuarters = 0.0; // début de son passage en cours (chaînes, changements)

        double ppq (std::int64_t at) const noexcept
        {
            return playing && samplesPerQuarter > 0.0
                       ? anchorPpq + static_cast<double> (at - anchorSample) / samplesPerQuarter
                       : anchorPpq;
        }
    };

    // Durée d'une division de calage en noires (QNT) ; 0 : Off.
    double quantQuarters (model::LoopQuantize quantize, const LoopClock& clock) noexcept;

    // Première frontière à partir de clock.sample, arrondie comme les pas de la grille. pattern :
    // début du pattern suivant tel que le séquenceur le joue ; sinon multiple de quarters.
    std::int64_t quantBoundary (const LoopClock& clock, bool pattern, double quarters) noexcept;

    struct LooperStatus
    {
        LooperState state = LooperState::Empty;
        bool armed = false;           // une action attend sa frontière
        std::int64_t frames = 0;      // longueur de la boucle, ou déjà enregistré
        float position = 0.0f;        // 0..1 dans la boucle
        bool synced = false;          // calée sur le transport
        double quarters = 0.0;        // longueur musicale d'une boucle calée
        bool backwards = false;       // la tête de lecture recule (REVERSE, ou retour d'un aller-retour)
    };

    // Looper d'une piste Pickup (module 2.10) : un tampon stéréo (LooperMemory), enregistrement,
    // lecture, overdub.
    //
    // Calage : avec QNT autre que OFF, l'enregistrement part à la frontière suivante (double-croche,
    // noire, mesure du morceau, ou début du pattern suivant tel que le séquenceur le joue) du
    // transport (il l'attend s'il est arrêté), dure un nombre entier de ces divisions (PTN : jusqu'à
    // un début de pattern, même de longueur différente), et la boucle est lue à la position musicale : elle suit les sauts et les
    // boucles de l'hôte, et le tempo (en variant sa vitesse, comme une bande) ; muette à l'arrêt.
    // Les actions suivantes attendent elles aussi la frontière. QNT OFF : boucle libre, actions
    // immédiates, lecture indépendante du transport.
    // Un changement de tempo ne change pas le nombre de divisions d'un enregistrement en cours.
    //
    // Raccord : pendant les kDeclickSeconds qui suivent l'enregistrement, le début de la boucle est
    // fondu avec la suite de l'entrée (pas de clic, l'attaque du premier temps reste).
    // Thread audio : tout est noexcept, sans allocation.
    class Looper
    {
    public:
        void prepare (double sampleRate) noexcept; // garde la boucle (même tampon), annule l'action armée
        // left = data, right = data + capacity. Autre tampon : boucle vidée.
        void setBuffer (float* data, std::int64_t capacity) noexcept;
        void reset() noexcept;

        void setSettings (const LooperSettings& newSettings) noexcept { settings = newSettings; }
        const LooperSettings& currentSettings() const noexcept { return settings; }
        void setMaster (const LoopMaster& newMaster) noexcept { master = newMaster; }
        LoopMaster asMaster() const noexcept; // present : une boucle finie
        bool hasLoop() const noexcept { return state != LooperState::Empty && state != LooperState::Recording; }
        bool isEmpty() const noexcept { return state == LooperState::Empty && action == Action::None; }

        void command (LooperCommand command, const LoopClock& clock) noexcept;
        void transportMoved (const LoopClock& clock) noexcept;   // départ ou saut : recale l'action armée
        void transportStopped (const LoopClock& clock) noexcept;

        // Écrit (écrase) la boucle lue et l'écoute de l'entrée dans outLeft / outRight.
        void process (const LoopClock& clock, const float* inA, const float* inB,
                      float* outLeft, float* outRight, int numSamples) noexcept;

        // Rien à calculer : vide, sans action ni fondu.
        bool isIdle() const noexcept { return state == LooperState::Empty && action == Action::None && playGate == 0.0; }
        LooperStatus status() const noexcept;

    private:
        enum class Action : std::uint8_t
        {
            None,
            StartRecord,
            EndRecordPlay,
            EndRecordOverdub,
            StartOverdub,
            StartReplace,
            EndOverdub,
            Play,
            Stop,
        };

        static constexpr std::int64_t kWaiting = -1; // en attente du départ du transport

        Action actionFor (LooperCommand command) const noexcept;
        std::int64_t recordEnd (const LoopClock& clock) const noexcept;
        void apply (const LoopClock& clock, std::int64_t now) noexcept;
        void startRecording (const LoopClock& clock, std::int64_t now) noexcept;
        void release (const LoopClock& clock) noexcept;
        void doubleLoop() noexcept;
        std::int64_t playBoundary (const LoopClock& clock) const noexcept;
        void finishRecording (LooperState next, bool full, bool byLength) noexcept;
        double positionAt (const LoopClock& clock, std::int64_t now) const noexcept;
        float read (int channel, double at) const noexcept;
        float sampleAt (int channel, std::int64_t frame) const noexcept;
        void overdub (double at, float left, float right) noexcept;

        double sampleRate = 48000.0;
        std::int64_t declickSamples = 96;
        double step = 1.0 / 96.0;
        float* buffer = nullptr;
        std::int64_t capacity = 0;
        LooperSettings settings;

        LooperState state = LooperState::Empty;
        Action action = Action::None;
        std::int64_t actionAt = 0;

        std::int64_t recorded = 0;    // trames enregistrées
        std::int64_t recordStart = 0; // échantillon absolu
        std::int64_t frames = 0;      // longueur de la boucle
        bool synced = false;
        bool byPattern = false;       // calée sur les débuts de pattern
        double recordSpq = 24000.0;   // échantillons par noire au départ de l'enregistrement
        double division = 4.0;        // noires : frontières de la boucle calée
        double divisionSamples = 96000.0;
        double loopQuarters = 4.0;
        double startQuarters = 0.0;   // position musicale de la première trame

        double freeCursor = 0.0;       // boucle libre : trames jouées (PTCH et aller-retour compris)
        std::int64_t recordLength = 0; // durée prévue de l'enregistrement, 0 : MAX
        double lengthQuartersAsked = 0.0; // durée musicale imposée (esclave d'un maître calé)
        bool playOnly = false;         // ONE : PLAY pressé pendant l'enregistrement
        std::int64_t fadeOutFrames = 0;
        std::int64_t doubleFrom = 0, copied = 0; // doublement en cours : copied < doubleFrom
        LoopMaster master;
        std::int64_t seam = 0;        // prochaine trame du raccord ; >= declickSamples : fini
        std::int64_t written = -1;    // dernière trame de l'overdub
        double playGate = 0.0, monitorGate = 0.0, overdubGate = 0.0;
        bool monitorSnaps = true;
        double position = 0.0;        // dernière trame lue
        bool movingBack = false;      // sens de la dernière lecture
    };
}
