#pragma once

#include "ConditionState.h"
#include "Playlist.h"
#include "../Constants.h"
#include "../Transport.h"
#include "../model/Project.h"

#include <array>
#include <cstdint>

namespace decatrack::seq
{
    // Un trig (Sample ou Lock) qui part, à l'échantillon exact du bloc.
    struct TrigEvent
    {
        int offset = 0;               // échantillon du bloc
        int track = 0;
        int patternId = 0;            // pattern du pas (identifiant global, module 2.8)
        const model::Part* part = nullptr; // part du pattern
        std::int64_t tick = 0;        // numéro absolu du pas sur la grille du pattern
        int stepIndex = 0;            // pas de la piste joué, 0..longueur de la piste - 1
        const model::Step* step = nullptr;
        const model::TrackSound* sound = nullptr;
        double samplesPerStep = 0.0;  // durée d'un pas au tempo du bloc
        std::int64_t gateSamples = 1; // durée de la note (Gate), commune à l'audio et au MIDI
        int midiChannel = 1;          // 1..kNumMidiChannels
        int midiNote = 0;
        int midiVelocity = 0;
        // Slide : le trig suivant de la piste et le temps qui l'en sépare ; nullptr sans slide.
        const model::Step* slideTo = nullptr;
        std::int64_t slideSamples = 0;
        // Reprises : rang du départ de TRIG COUNT (0 : le premier) et temps écoulé depuis le trig du
        // pas (retrig compris).
        int countRepeat = 0;
        std::int64_t repeatDelay = 0;
    };

    // Ce qui reçoit les événements du séquenceur, dans l'ordre du temps (offsets croissants).
    // Thread audio : noexcept, sans allocation. Les pointeurs de TrigEvent ne valent que pendant
    // l'appel.
    class SequencerListener
    {
    public:
        virtual ~SequencerListener() = default;

        virtual void onTrig (const TrigEvent& event) noexcept = 0;

        // Pattern joué à partir de cet échantillon (module 2.10 : machines des pistes). Appelé à
        // chaque bloc à l'arrêt, au départ et à un saut, puis à chaque changement de pattern, à sa
        // place parmi les trigs ; l'auditeur ignore une répétition.
        virtual void onPattern (int offset, int patternId) noexcept { (void) offset; (void) patternId; }

        // Avant chaque trig : sound est une copie du son de la part, que l'auditeur peut changer
        // (scènes, module 2.7). C'est elle que portent TrigEvent::sound, le Gate et la note MIDI.
        virtual void shapeSound (int offset, int track, const model::Part& part, model::TrackSound& sound) noexcept
        {
            (void) offset; (void) track; (void) part; (void) sound;
        }

        // Trig d'enregistrement (module 2.9), avant tous les trigs Sample et Lock du même instant :
        // event.step et event.sound donnent les réglages du recorder. Ni note ni MIDI.
        virtual void onRecordTrig (const TrigEvent& event) noexcept { (void) event; }

        // Trig Lock ou trigless (sans note) : event.step porte les p-locks à appliquer à la note en
        // cours de la piste ; step->trig dit lequel (trigless : LFO et enveloppes relancés).
        // gateSamples, midiNote et midiVelocity n'ont pas de sens (aucune note MIDI).
        virtual void onLockTrig (const TrigEvent& event) noexcept { (void) event; }

        // Fin de la note MIDI d'une piste : fin du Gate, nouveau trig sur la piste, ou arrêt.
        virtual void onNoteOff (int offset, int track, int midiChannel, int midiNote) noexcept
        {
            (void) offset; (void) track; (void) midiChannel; (void) midiNote;
        }
    };

    // Passage de pattern à une position musicale (module 2.10).
    struct PatternSpan
    {
        int patternId = 0;
        int entry = 0;              // rang dans la suite
        double startQuarters = 0.0; // début de ce passage, en noires
        double quarters = 4.0;      // sa durée
    };

    // Pas d'une piste le plus proche d'un instant (enregistrement des notes).
    struct NearestStep
    {
        int patternId = 0;
        std::int64_t tick = 0; // comme TrigEvent::tick
        int step = 0;          // pas de la piste
        int microTiming = 0;   // écart de l'instant à ce pas, en 1/24 de pas (sans quantification)
    };

    // Séquenceur de base (module 1.3) : joue la sélection (pattern ou chaîne) d'un Project publié.
    //
    // Banks et chaînes (module 2.8) : à l'arrêt, au départ et à un saut de l'hôte, la sélection
    //   s'applique tout de suite et la suite est ancrée au début du morceau. En lecture, une nouvelle
    //   sélection attend la fin du pattern en cours (fin de l'entrée de la chaîne), puis démarre à son
    //   premier pas : ancre à cette frontière, conditions 1ST et a:b recomptées. Voir Playlist.
    //   setPattern impose un pattern et fait ignorer la sélection du projet (bancs de test).
    //
    // Grille : un pas = pattern.stepPpq() noires (double-croche x échelle). Le numéro de pas
    //   (« tick ») vient de la position musicale du Transport : tick = floor (ppq / stepPpq).
    //   Le pattern est donc calé sur l'hôte (début du morceau = pas 1 de chaque piste) ; un saut
    //   ou une boucle du DAW tombe sur le bon pas. En horloge interne, il repart du pas 1 à Play.
    // Polymétrie : la piste t joue le pas tick modulo pattern.trackLength (t).
    // Swing : les ticks impairs sont retardés de pattern.swingDelayPpq (piste), arrondi à l'échantillon,
    //   même si le retard déborde sur le bloc suivant.
    // Micro-timing (module 2.2) : un trig tombe à grille + swing + microTiming / 24 de pas, arrondi à
    //   l'échantillon. En avance (micro-timing négatif) : programmé dès le pas précédent de la grille ;
    //   le premier pas après un départ ou un saut de l'hôte ne peut pas être en avance (il joue à
    //   l'heure de la grille, plus le swing). Les trigs en attente débordent librement sur les blocs
    //   suivants (file de taille fixe).
    // Conditions (module 2.2) : évaluées par ConditionState quand le trig tombe, pour les trigs
    //   Sample ET Lock ; un trig dont la condition est fausse ne fait rien (ni note, ni MIDI, ni
    //   lock), compté par skippedTrigs(). Mode Fill : setFill.
    // Reprises : TRIG COUNT (ParamId::TrigCount) fait partir le trig jusqu'à 8 fois avant le pas suivant,
    //   le retrig (RetrigCount, RetrigTime) le répète après chaque départ. La condition n'est évaluée
    //   qu'au premier départ ; le trig Sample suivant de la piste coupe ce qui reste.
    // Trigs : un trig Sample émet onTrig, un trig Lock émet onLockTrig (p-locks sur la note en
    //   cours, sans note MIDI ni coupure de la note). Chaque trig Sample ouvre une
    //   note MIDI sur le canal de la piste, fermée à la fin du Gate, au trig suivant de la piste
    //   (monophonie) ou à l'arrêt du transport.
    //
    // Les notes tombent à l'échantillon près et ne dépendent pas de la taille des blocs (à tempo
    // constant). Thread audio : tout est noexcept, sans allocation ni verrou.
    class Sequencer
    {
    public:
        // gridSlot : grille du Transport utilisée (une par séquenceur qui partage un Transport).
        explicit Sequencer (int gridSlot = 0) noexcept : slot (gridSlot) { clearPending(); }

        // Impose le pattern joué : la sélection du projet n'est plus lue.
        void setPattern (int bank, int pattern) noexcept;

        // Pattern en cours (identifiant global), rang dans la chaîne, et vrai si la sélection du
        // projet attend la fin du pattern.
        int currentPatternId() const noexcept { return playingId; }
        int chainPosition() const noexcept { return playingEntry; }
        bool changePending() const noexcept { return pendingChange; }

        // Passage en cours à la position ppq. relocated : comme au départ et à un saut de l'hôte
        // (sélection du projet, calée au début du morceau) ; sinon la suite jouée et son ancre.
        PatternSpan patternAt (const model::Project& project, double ppq, bool relocated) const noexcept;

        // Passage qui jouera à partir de ppq en lecture continue : comme patternAt, mais à une
        // frontière, la sélection en attente est déjà prise (tolerance en noires).
        PatternSpan upcomingSpan (const model::Project& project, double ppq, bool relocated, double tolerance) const noexcept;

        // Oublie les notes MIDI en cours, les trigs en attente et la mémoire des conditions, sans
        // rien émettre.
        void reset() noexcept;

        // Piste en enregistrement de notes (-1 : aucune) : ses trigs Sample jouent même en MIDI IN.
        void setRecordingTrack (int track) noexcept { recordingTrack = track; }

        // En lecture : pas de la piste le plus proche de la position ppq, swing compris, sans
        // micro-timing (SequencerRecord.cpp). Un changement de pattern demandé compte dès sa frontière.
        NearestStep nearestStep (const model::Project& project, int track, double ppq) const noexcept;

        // One-shots (2d) : un trig one-shot qui joue désarme ceux de sa sorte (lecture ou enregistrement)
        // sur sa piste (bit t), dans tous les patterns. L'arrêt et les sauts ne réarment pas ; reset() si.
        void armOneShots (std::uint32_t tracks) noexcept { spentPlay &= ~tracks; }
        void disarmOneShots (std::uint32_t tracks) noexcept { spentPlay |= tracks & kAllTracksMask; }
        void armRecordOneShots (std::uint32_t tracks) noexcept { spentRecord &= ~tracks; }
        void disarmRecordOneShots (std::uint32_t tracks) noexcept { spentRecord |= tracks & kAllTracksMask; }
        std::uint32_t spentOneShots() const noexcept { return spentPlay; }
        std::uint32_t spentRecordOneShots() const noexcept { return spentRecord; }
        // Thread audio : mode Fill (conditions FILL / !FILL), effet sur les trigs suivants.
        void setFill (bool active) noexcept { conditions.setFill (active); }
        bool fillActive() const noexcept { return conditions.fillActive(); }

        // Après transport.beginBlock(). Émet les événements du bloc vers listener.
        void process (Transport& transport, const model::Project& project, SequencerListener& listener) noexcept;

        // Pas joué par une piste de longueur length au tick donné (tick négatif compris).
        static int stepOfTick (std::int64_t tick, int length) noexcept;

        int trigsFired() const noexcept { return trigCount; }     // trigs Sample
        int lockTrigsFired() const noexcept { return lockCount; } // trigs Lock
        int recordTrigsFired() const noexcept { return recordCount; }
        int skippedTrigs() const noexcept { return skipCount; }   // trigs dont la condition était fausse

        // Dernier pas de la grille atteint (tick du pattern en cours, avant le retard du swing) ; -1 à l'arrêt ou
        // juste après un départ ou un saut, tant qu'aucun pas n'est tombé. Pour l'indicateur de pas
        // de l'UI : pas d'une piste = stepOfTick (currentTick(), pattern.trackLength (piste)).
        std::int64_t currentTick() const noexcept { return lastGridTick; }
        // Idem pour une piste qui a sa propre vitesse (Pattern::trackScale) : pas = stepOfTick (currentTrackTick (piste), longueur).
        std::int64_t currentTrackTick (int track) const noexcept
        {
            return lastGridTick < 0 ? -1 : lastTrackTick[static_cast<std::size_t> (track)];
        }

    private:
        struct Context
        {
            const model::Project& project;
            const Playlist& target; // sélection du bloc
            double samplesPerQuarter;
            SequencerListener& listener;
        };

        struct HeldNote
        {
            bool active = false;
            std::int64_t offAt = 0; // échantillon du note off, relatif au début du bloc courant
            int channel = 1;
            int note = 0;
        };

        // Un trig programmé : piste, pas de la grille et échantillon où il tombe.
        struct PendingTrig
        {
            std::int64_t offset = 0;    // relatif au début du bloc courant
            std::int64_t unit = 0;      // instant du pas sur la grille (unités de Playlist)
            std::int64_t tick = 0;      // pas du pattern
            std::int64_t startTick = 0; // premier tick joué depuis le départ (condition 1ST)
            int track = 0;
            int patternId = 0;
            bool record = false;        // trig d'enregistrement du pas
            int repeat = 0;             // retrig : numéro de la reprise, 0 pour le trig du pas
            int countRepeat = 0;        // TRIG COUNT : numéro du départ, 0 pour le premier
            std::int64_t span = 0;      // du trig du pas au pas suivant, en échantillons
            std::int64_t since = 0;     // reprise : temps depuis le trig du pas
        };

        static constexpr std::uint32_t kAllTracksMask = (std::uint32_t { 1 } << kNumTracks) - 1u;

        // Au plus 3 trigs en attente par piste (retard du pas précédent, pas courant, avance du
        // suivant) ; marge pour un changement vers un pattern à pas plus courts.
        static constexpr int kMaxPending = kNumTracks * 13; // trig, enregistrement et ses reprises (une de chaque sorte)

        void atUnit (std::int64_t unit, int offset, const Context& context) noexcept;
        void scheduleStep (const StepPosition& at, std::int64_t unit, int offset, const Context& context) noexcept;
        void scheduleEarly (const StepPosition& at, std::int64_t unit, int offset, const Context& context) noexcept;
        void push (const PendingTrig& trig) noexcept;
        void pushStep (const model::Step& step, PendingTrig trig) noexcept; // son trig et son enregistrement
        void dropPending (int track, std::int64_t unit) noexcept;
        void firePending (std::int64_t upTo, const Context& context) noexcept; // offset <= upTo, dans l'ordre
        int nextPending (std::int64_t upTo) const noexcept;                   // -1 : aucun
        void fireTrig (const PendingTrig& trig, const Context& context) noexcept;
        static bool hasOwnScale (const model::Pattern& pattern) noexcept
        {
            for (int t = 0; t < kNumTracks; ++t)
                if (! pattern.followsScale (t))
                    return true;

            return false;
        }
        // Reprises en attente d'une piste : retrigs, et départs de TRIG COUNT si counted.
        void dropRepeats (int track, bool counted) noexcept;
        void scheduleCount (const PendingTrig& trig, const model::Step& step, const model::TrackSound& sound) noexcept;
        void scheduleRetrig (const PendingTrig& trig, const model::Step& step, const model::TrackSound& sound,
                             double samplesPerStep) noexcept;
        static void findSlide (TrigEvent& event, const model::Pattern& pattern, const PendingTrig& trig,
                               double samplesPerQuarter) noexcept;
        void flushNoteOffs (std::int64_t upTo, SequencerListener& listener) noexcept; // offAt <= upTo
        void releaseAll (SequencerListener& listener) noexcept;
        void clearPending() noexcept;

        int slot = 0;
        // Suite jouée : ancre sur la grille, position de départ (1ST), pattern en cours.
        Playlist playing {};
        StepPosition start {};
        std::int64_t origin = 0;
        bool haveStart = false;
        bool needsSync = true;
        bool pendingChange = false;
        int forcedId = -1;
        int recordingTrack = -1;
        int playingId = 0;
        int playingEntry = 0;
        int trigCount = 0;
        int lockCount = 0;
        int recordCount = 0;
        int skipCount = 0;
        std::int64_t lastGridTick = -1;
        std::array<std::int64_t, kNumTracks> lastTrackTick {};

        std::array<HeldNote, kNumTracks> held {};
        ConditionState conditions;
        std::uint32_t spentPlay = 0, spentRecord = 0; // pistes dont les one-shots ont joué (ou désarmés)

        // Changement de pattern à annoncer, à sa place parmi les trigs en attente.
        struct PendingPattern
        {
            bool active = false;
            std::int64_t offset = 0, unit = 0;
            int patternId = 0;
        };

        PendingPattern patternChange {};
        std::array<PendingTrig, kMaxPending> pending {};
        int pendingCount = 0;
        std::array<std::int64_t, kNumTracks> earlyUnit {}; // pas déjà programmé en avance, par piste
        std::array<int, kNumTracks> earlyId {};            // et le pattern dont il vient
    };
}
