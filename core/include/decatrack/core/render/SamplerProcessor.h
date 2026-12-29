#pragma once

#include <decatrack/core/render/Keyboard.h>

#include "RenderProcessor.h"
#include "../Constants.h"
#include "../fx/TrackFx.h"
#include "../live/LiveRack.h"
#include "../live/RecorderRack.h"
#include "../mix/Mixer.h"
#include "../mod/TrackLfos.h"
#include "../model/Project.h"
#include "../model/SceneMorph.h"
#include "../rt/SnapshotExchange.h"
#include "../rt/SpscFifo.h"
#include "../sample/SampleManager.h"
#include "../midi/MidiMachine.h"
#include "../seq/MidiEventBuffer.h"
#include "../seq/Sequencer.h"
#include "../voice/TrackVoice.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <optional>
#include <vector>

namespace decatrack::render
{
    // Hors de SamplerProcessor : Apple clang refuse une structure imbriquée, à valeurs par défaut, dans SpscFifo.
    struct SamplerPlayRequest
    {
        int track = 0, semitones = 0, slice = 0, slot = 0;
        bool on = false;
        int pad = -1; // KeyboardAction d'une touche de jeu enregistrable, sinon -1
        int velocity = 0, retrig = 0; // voir playNote
    };

    // Moteur hors ligne (et futur moteur du plugin) : le séquenceur (seq::Sequencer) joue la sélection
    // (pattern ou chaîne, module 2.8) du dernier Project publié, avec de vraies voix de sample : une TrackVoice par
    // piste (kNumTracks), passée par le mixeur (mix::Mixer : niveau, balance, mute, solo, routage
    // vers le mix principal et la sortie séparée de la piste, master ; réglages du Project).
    //
    // À chaque trig Sample, la piste démarre une note à l'échantillon exact du trig (grille, swing,
    // polymétrie : voir Sequencer), avec le sample de la part (machine Flex ou Static, slot) et ses
    // paramètres, remplacés par les p-locks du pas : Pitch, Start, Length, Volume, Pan, ADSR, Gate
    // (en pas), Loop, Slice, Stretch, Rate (module 2.3). Un trig Lock ne redéclenche rien : ses p-locks Pitch, Volume et Pan
    // s'appliquent à la note en cours de la piste (voir lockTrigParams) et y restent jusqu'au trig
    // suivant ; ses autres p-locks n'ont d'effet qu'au départ d'une note, donc aucun.
    //
    // Machines sans sample (module 2.10, SamplerLive.cpp et live::LiveRack) : Thru traite l'entrée
    // audio (porte ouverte en continu si la piste n'a aucun trig Sample dans le pattern, sinon
    // ouverte par les trigs : ADSR et Gate), Neighbor traite la sortie de la piste précédente (qui
    // quitte le mix), Pickup est un looper (looperCommand). Leur son (part, scènes, p-locks du
    // dernier trig) agit sans note ; leurs trigs sortent en MIDI comme les autres.
    //
    // Après sa voix, chaque piste passe par son filtre et son EQ (fx::TrackFx, module 2.4), avant le
    // mixeur : réglés à chaque trig Sample qui démarre une note (part + p-locks, enveloppe du filtre
    // relancée), et par les p-locks de filtre et d'EQ d'un trig Lock (voir lockTrigFxParams).
    // Puis (module 2.6) par ses deux slots d'effet (fx::FxSlot), réglés de la même façon (type et
    // réglages A..F, p-lockables, aussi par un trig Lock) ; leurs traînes continuent après la note,
    // et le delay synchronisé suit le tempo du bloc.
    //
    // Les trois LFO de chaque piste (mod::TrackLfos, module 2.5) sont réglés et redémarrés comme le
    // filtre : à chaque trig Sample qui démarre une note (part + p-locks, puis redémarrage selon leur
    // mode), et changés par les p-locks de LFO d'un trig Lock. Leur valeur à l'instant du trig règle
    // Start, Length et Rate de la note ; les destinations continues (Pitch, Volume, Pan, filtre, EQ)
    // sont mises à jour sur une grille de kControlInterval échantillons comptés depuis prepare (et à
    // chaque trig) : volume, pan et filtre en rampe linéaire jusqu'au point suivant, pitch et gains
    // d'EQ par paliers. Le rendu ne dépend donc pas de la taille des blocs. Aucun LFO actif : rien
    // n'est calculé ni découpé, rendu identique à celui d'avant le module 2.5.
    //
    // Scènes et crossfader (module 2.7) : à chaque trig, le son de la part passe par les scènes de
    // ses côtés A et B (model::morphSound) avant les p-locks, pour l'audio comme pour le MIDI. La
    // position (setCrossfader) suit une rampe de kCrossfadeSeconds ; quand elle bouge, ou quand le
    // projet change, les réglages qu'un trig Lock sait changer (pitch, volume, pan, filtre, EQ,
    // effets, LFO) suivent aussi la note en cours, sur la grille de kControlInterval. Les autres
    // prennent leur valeur au trig suivant. Sans lock de scène, rien n'est calculé.
    //
    // Project : acquis par SnapshotExchange::acquireLatest() une fois par bloc (lu en const, jamais
    // copié ni détruit ici). Samples : acquireSlots() une fois par bloc. La voix v de la piste t
    // utilise le flux Static t * kVoicesPerTrack + v du gestionnaire (nullptr s'il n'existe pas).
    // MIDI : midiOutput() donne les notes du dernier bloc (canal de la piste, offsets du bloc).
    // Arrêt du transport : release de toutes les notes, note off MIDI.
    class SamplerProcessor final : public RenderProcessor
    {
    public:
        SamplerProcessor (rt::SnapshotExchange<model::Project>& projects, sample::SampleManager& samples);

        void prepare (double sampleRate, int maxBlockSize, int numOutputChannels) override;
        void process (Transport& transport, const AudioBlockView& output) noexcept override;
        void setInput (const AudioBlockView& input) noexcept override;

        // Tempo par pattern (Project::patternTempo) : un bloc s'arrête à la frontière des patterns.
        int applyTempo (Transport& transport, int maxSamples) noexcept override;

        // Loopers des pistes Pickup et recorders. reserveLoopers : hors audio, après chaque changement
        // du projet (alloue les tampons manquants des deux). looperCommand : un seul thread
        // (l'interface).
        void reserveLoopers (const model::Project& projectToPrepare);
        void setMaxLoopSeconds (double seconds) noexcept // avant prepare, loopers et recorders
        {
            maxRecordSeconds = seconds;
            rack.setMaxLoopSeconds (seconds);
        }
        bool looperCommand (int track, live::LooperCommand command) noexcept { return rack.pushCommand (track, command); }
        live::LooperStatus looperStatus (int track) const noexcept { return rack.status (track); }
        bool looperCopy (int track, render::MultiChannelBuffer& out) const { return rack.copyLoop (track, out); }
        int looperPeaks (int track, float* out, int bins) const noexcept { return rack.peaks (track, out, bins); }

        // Recorders (module 2.9, SamplerRecord.cpp) : un par piste, lancé par les trigs
        // d'enregistrement du pattern ou par les touches REC (réglages RecSource, RecLength, RecQuant
        // de la part en cours, scènes comprises), et joué par le slot Flex recorderSlot (piste).
        // reserveRecorders : hors audio, avant une touche sur une piste que le projet n'utilise pas
        // encore. recorderCommand : un seul thread (l'interface).
        void reserveRecorders (std::uint32_t trackMask) { recorders.reserve (trackMask); }
        // RAM des tampons d'enregistrement (recorders et loopers), en octets : tout thread.
        std::size_t recordMemoryBytes() const noexcept { return recorders.memoryBytes() + rack.memoryBytes(); }
        bool recorderCommand (int track, live::RecorderCommand command) noexcept { return recorders.pushCommand (track, command); }
        live::RecorderStatus recorderStatus (int track) const noexcept { return recorders.status (track); }

        // Jeu en direct (touches CHROM et SLICE, SamplerPlay.cpp) : un seul thread (l'interface).
        // playNote joue la piste avec le son de la part (scènes comprises), hauteur décalée de
        // semitones, slice 1..64 (0 : celle de la part), slot de sample 1..128 (0 : celui de la
        // part) ; la note tient jusqu'à releaseNote, et au
        // moins la durée de Gate. Sans note MIDI ; sans effet sur une machine sans sample.
        // false : piste invalide ou file pleine.
        // pad : touche de jeu CHROM, SLICE ou SLOT, enregistrable (voir setRecordTrack).
        // velocity 1..127 : Volume de la note (pads VELOCITIES), 0 : celui de la part.
        // retrig n > 0 (pads RETRIGS) : la note repart tous les 1/n de ronde, calée à l'échantillon
        // sur son départ, tant qu'elle n'est pas relâchée.
        bool playNote (int track, int semitones, int slice = 0, int slot = 0,
                       std::optional<KeyboardAction> pad = std::nullopt, int velocity = 0, int retrig = 0) noexcept;
        bool releaseNote (int track) noexcept;

        // Clavier MIDI (SamplerKeyboard.cpp). setKeyboard : tout thread. Les notes du canal réglé jouent
        // comme les pads ; popKeyboardNote les rend à l'interface (un seul thread).
        void setKeyboard (const KeyboardSetup& setup) noexcept;
        bool popKeyboardNote (KeyboardNote& note) noexcept { return keyboardNotes.tryPop (note); }

        // Enregistrement sur les pas (SamplerNoteRecord.cpp). setRecordTrack : tout thread, -1 : aucune
        // piste ; pads : mode CHROM, SLICE ou SLOT à l'écran, que suivent alors les notes reçues
        // (sinon : comme en MIDI IN). La piste joue les notes de son canal (même sans MIDI IN ni
        // clavier) et ses trigs ; en lecture, ses notes et ses pads sont rendus à l'interface
        // (popRecordedNote, un seul thread).
        void setRecordTrack (int track, std::optional<KeyboardAction> pads = std::nullopt) noexcept
        {
            const int mode = pads ? static_cast<int> (*pads) + 1 : 0;
            recordRequest.store (track < 0 ? -1 : track | mode << 8, std::memory_order_relaxed);
        }
        bool popRecordedNote (RecordedNote& note) noexcept { return recordedNotes.tryPop (note); }

        // Notes reçues (SamplerMidiIn.cpp), thread audio, avant process : offset dans le bloc suivant,
        // offsets croissants. Les pistes en MIDI IN dont c'est le canal les jouent : 60 = hauteur
        // d'origine (piste découpée : 36 = slice 1), vélocité = Volume, note tenue jusqu'au note off.
        // CC 120 et 123 relâchent le canal. Sans note MIDI en sortie.
        void addMidiInput (int offset, std::uint8_t status, std::uint8_t data1, std::uint8_t data2) noexcept
        {
            incomingMidi.add (offset, status, data1, data2);
        }

        // Paramètres de note d'une piste pour un pas : part + p-locks (Gate converti en échantillons).
        // setup : réglages du sample joué (slices, BPM d'origine). Slice choisit la slice (voir
        // model::sliceIndex) ; avec Stretch et un BPM d'origine, rate = Rate x tempo / BPM.
        static voice::NoteParams noteParams (const model::TrackSound& sound, const model::Step& step,
                                             double samplesPerStep, const model::SampleSetup& setup = model::kNoSampleSetup,
                                             double tempo = model::kDefaultTempo) noexcept;

        // Réglages d'une note en cours après un trig Lock : ceux de la note, remplacés par les
        // p-locks Pitch, Volume et Pan du pas ; nullopt si le pas n'en a aucun.
        static std::optional<voice::LiveParams> lockTrigParams (const voice::LiveParams& current,
                                                                const model::Step& step) noexcept;

        // Réglages du filtre, de l'EQ et des effets d'une piste pour un pas : part + p-locks.
        static fx::TrackFxParams fxParams (const model::TrackSound& sound, const model::Step& step) noexcept;

        // Après un trig Lock : réglages en cours, remplacés par les p-locks de filtre (type, coupure,
        // résonance, profondeur d'enveloppe ; pas Attack ni Decay du filtre, qui n'agissent qu'au
        // départ d'une note), d'EQ et d'effet (type, A..F) du pas ; nullopt si le pas n'en a aucun.
        static std::optional<fx::TrackFxParams> lockTrigFxParams (const fx::TrackFxParams& current,
                                                                 const model::Step& step) noexcept;

        // Réglages des LFO d'une piste pour un pas : part + p-locks.
        static mod::TrackLfoParams lfoParams (const model::TrackSound& sound, const model::Step& step) noexcept;

        // Après un trig Lock : réglages en cours, remplacés par les p-locks de LFO du pas (tous, forme
        // dessinée comprise ; le redémarrage n'a lieu qu'au trig Sample suivant) ; nullopt sans lock
        // de LFO.
        static std::optional<mod::TrackLfoParams> lockTrigLfoParams (const mod::TrackLfoParams& current,
                                                                    const model::Step& step) noexcept;

        // Pas de la grille de mise à jour des modulations, en échantillons.
        static constexpr int kControlInterval = 32;

        // Durée du lissage d'un déplacement du crossfader.
        static constexpr double kCrossfadeSeconds = 0.020;

        // Tout thread : position du crossfader, 0 = scène A, 1 = scène B ; lue au début de chaque
        // bloc. Les côtés coupés viennent du projet (Project::sceneMute).
        void setCrossfader (float position) noexcept { crossfader.store (position, std::memory_order_relaxed); }
        float crossfaderPosition() const noexcept { return crossfader.load (std::memory_order_relaxed); }

        // Tout thread : sorties séparées activées par l'hôte (bit t = piste t, voir mix::trackOutputBit).
        // Une piste en routage Auto dont la sortie est active quitte le mix principal. 0 par défaut
        // (banc, standalone) : en Auto, chaque piste va au mix et à sa sortie séparée.
        void setActiveTrackOutputs (std::uint32_t mask) noexcept { activeOutputs.store (mask, std::memory_order_relaxed); }

        // Tout thread : pistes qui sonnaient à la fin du dernier bloc (bit t = piste t).
        std::uint32_t soundingTracks() const noexcept { return soundingMask.load (std::memory_order_relaxed); }

        // Tout thread : tête de lecture de la note en cours d'une piste (fin du dernier bloc).
        voice::Playhead playhead (int track) const noexcept
        {
            return voice::Playhead::unpack (playheads[static_cast<std::size_t> (track)].load (std::memory_order_relaxed));
        }

        // One-shots (2d, SamplerTrigless.cpp), tout thread : réarme (ou désarme) ceux des pistes du
        // masque (bit t), de lecture (play) et / ou d'enregistrement (record). Effet au début du bloc.
        void armOneShots (std::uint32_t tracks, bool play = true, bool record = true) noexcept;
        void disarmOneShots (std::uint32_t tracks, bool play = true, bool record = true) noexcept;
        // Pistes dont les one-shots ont joué ou sont désarmés (demandes en attente comprises).
        std::uint32_t spentOneShots() const noexcept;
        std::uint32_t spentRecordOneShots() const noexcept;

        // Tout thread : mode Fill (conditions FILL / !FILL), lu au début de chaque bloc.
        void setFill (bool active) noexcept { fill.store (active, std::memory_order_relaxed); }
        bool fillActive() const noexcept { return fill.load (std::memory_order_relaxed); }

        // Tout thread : pistes dont le delay est gelé en direct (bit t = piste t) et longueur de leur
        // boucle en 1/64 de noire (0 : celle du delay), lus à chaque bloc. rate n > 0 (pads FREEZE) :
        // boucle de 1/n de ronde, à la place de time.
        void setFreeze (std::uint32_t tracks, int time = 0, int rate = 0) noexcept
        {
            freezeLoop.store (time, std::memory_order_relaxed);
            freezeRateDivisor.store (rate, std::memory_order_relaxed);
            freeze.store (tracks, std::memory_order_relaxed);
        }

        std::uint32_t freezeMask() const noexcept { return freeze.load (std::memory_order_relaxed); }
        int freezeTime() const noexcept { return freezeLoop.load (std::memory_order_relaxed); }
        int freezeRate() const noexcept { return freezeRateDivisor.load (std::memory_order_relaxed); }

        mix::MixerMeters& meters() noexcept { return mixer.meters(); }
        const mix::Mixer& getMixer() const noexcept { return mixer; }

        int notesStarted() const noexcept { return noteCount; }
        const voice::TrackVoice& track (int index) const noexcept { return voices[static_cast<std::size_t> (index)]; }
        const fx::TrackFx& trackFx (int index) const noexcept { return effects[static_cast<std::size_t> (index)]; }
        const mod::TrackLfos& trackLfos (int index) const noexcept { return lfos[static_cast<std::size_t> (index)]; }
        const seq::MidiEventBuffer& midiOutput() const noexcept { return midi; }
        const seq::Sequencer& getSequencer() const noexcept { return sequencer; }

    private:
        // Reçoit les événements du séquenceur : rend l'audio jusqu'à l'offset, puis agit.
        class Listener final : public seq::SequencerListener
        {
        public:
            explicit Listener (SamplerProcessor& owner) noexcept : processor (owner) {}
            void shapeSound (int offset, int track, const model::Part& part, model::TrackSound& sound) noexcept override;
            void onTrig (const seq::TrigEvent& event) noexcept override;
            void onLockTrig (const seq::TrigEvent& event) noexcept override;
            void onRecordTrig (const seq::TrigEvent& event) noexcept override;
            void onPattern (int offset, int patternId) noexcept override;
            void onNoteOff (int offset, int track, int midiChannel, int midiNote) noexcept override;

            const AudioBlockView* output = nullptr; // valable pendant process()
            int position = 0;                       // échantillons du bloc déjà rendus

        private:
            SamplerProcessor& processor;
        };

        using PlayRequest = SamplerPlayRequest;

        // Retrig d'un pad tenu (SamplerPlay.cpp) : un par piste.
        struct PadRetrig
        {
            bool active = false;
            double at = 0.0; // échantillon absolu de la prochaine reprise
            PlayRequest request;
        };

        // Départ reporté d'une note jouée à la main (TRIG QUANT du sample, SamplerTrigQuant.cpp) : une par piste.
        struct DeferredStart
        {
            enum class Kind : std::uint8_t { Pad, Midi };
            bool active = false, released = false; // released : la touche a été relâchée avant le départ
            Kind kind = Kind::Pad;
            std::int64_t at = 0;                   // échantillon absolu du départ
            PlayRequest request;
            int note = 0, velocity = 0, key = -1;  // key : note tenue (clavier, MIDI IN), -1 : un pad
        };

        // true : le départ est reporté à la prochaine frontière du sample ; startPlayed et startMidiNote
        // le rappellent à l'heure (startingDeferred).
        bool deferManual (int track, const model::TrackSound& sound, int slot, int offset, const DeferredStart& start) noexcept;
        int nextDeferred (int offset, bool including) const noexcept; // piste dont le départ tombe avant offset, -1 : aucune
        void startDeferred (int track, int offset) noexcept;
        void cancelDeferred() noexcept;
        void releaseDeferred (int track) noexcept { deferred[static_cast<std::size_t> (track)].released = deferred[static_cast<std::size_t> (track)].active
                                                                                                           || deferred[static_cast<std::size_t> (track)].released; }

        // Jeu en direct (SamplerPlay.cpp).
        void preparePlay();
        void takePlayRequests (double quarterSamples) noexcept;
        // velocity 0 : le volume de la part. false : rien n'a sonné.
        bool startPlayed (const PlayRequest& request, double quarterSamples, int offset = 0, int velocity = 0) noexcept;
        // Reprises des pads RETRIGS : comme les départs reportés, à l'échantillon.
        int nextRetrig (int offset, bool including) const noexcept; // piste dont la reprise tombe avant offset, -1 : aucune
        int retrigDue (int track) const noexcept;                   // offset dans le bloc
        void repeatRetrig (int track, int offset) noexcept;

        // Clavier MIDI (SamplerKeyboard.cpp).
        static int heldNoteKey (int channel, int note) noexcept { return (channel - 1) * 128 + note; }
        KeyboardSetup keyboardSetup() const noexcept;
        void playKeyboardNote (int track, int note, int velocity, int offset, const KeyboardSetup& setup) noexcept;
        void releaseKeyboardNotes (int channel, int note, bool all) noexcept;

        // Notes reçues (SamplerMidiIn.cpp).
        void prepareMidiInput();
        // Rend jusqu'à offset en jouant au passage les notes reçues (celles d'offset si including).
        void advance (int offset, bool including) noexcept;
        void applyMidiInput (const seq::MidiEvent& event, int offset) noexcept;
        void startMidiNote (int track, int note, int velocity, int offset) noexcept;
        bool isSliced (int track, const model::TrackSound& sound) const noexcept;
        void releaseMidiNotes() noexcept
        {
            midiHeld.fill (-1);
            keyHeld.fill (-1);
        }

        // Enregistrement des notes (SamplerNoteRecord.cpp).
        void prepareNoteRecord() noexcept;
        void beginNoteRecordBlock (const Transport& transport) noexcept;
        // true : la note sera écrite sur un pas.
        bool recordNote (int track, int key, model::ParamId param, float value, bool fromPads, int velocity, int offset) noexcept;
        void endRecordedNote (int offset) noexcept;
        void releaseRecordedNote (int channel, int note, bool all, int offset) noexcept;
        // Le trig vient d'être joué à la main (note en avance sur son pas) : ne pas le rejouer.
        bool alreadyPlayed (const seq::TrigEvent& event) noexcept;

        // Touche de jeu enregistrée, et sa clé (les notes reçues ont une clé positive ou nulle).
        void recordPad (const PlayRequest& request) noexcept;
        static int padRecordKey (int track) noexcept { return -1 - track; }

        // Note en cours d'enregistrement.
        struct HeldRecord
        {
            bool active = false, fromPads = false;
            int key = -1, patternId = 0, track = 0, step = 0;
            std::int64_t start = 0;
            double samplesPerStep = 6000.0;
            double retrigSamples = 0.0; // pad RETRIGS : intervalle des reprises, 0 : aucune
        };

        struct PlayedTick
        {
            int patternId = -1;
            std::int64_t tick = 0;
        };

        void triggerVoice (const seq::TrigEvent& event) noexcept;
        void applyLockTrig (const seq::TrigEvent& event) noexcept;

        // Trigless trig et one-shots (SamplerTrigless.cpp).
        void applyTriglessTrig (const seq::TrigEvent& event) noexcept;
        void prepareOneShots() noexcept;
        void takeOneShotCommands() noexcept;
        void publishOneShots() noexcept;
        void renderSegment (const AudioBlockView& output, int start, int end) noexcept;
        void renderMaster (int master, const AudioBlockView& output, int start, int numSamples, float* left,
                           float* right) noexcept;

        // LFO (SamplerLfo.cpp).
        void beginLfoBlock (const Transport& transport) noexcept;
        mod::LfoTime lfoTime (std::int64_t sample) const noexcept;
        bool anyModulation() const noexcept;
        void updateModulation (std::int64_t sample) noexcept;
        void applyModulation (int track, const mod::LfoOffsets& offsets, int rampSamples) noexcept;
        void triggerLfos (const seq::TrigEvent& event, voice::NoteParams& params) noexcept;
        void applyLockTrigLfos (const seq::TrigEvent& event) noexcept;

        // Scènes (SamplerScenes.cpp).
        // Position lissée : fonction de l'échantillon, donc indépendante de la taille des blocs.
        struct CrossfadeRamp
        {
            float from = 0.0f, to = 0.0f;
            std::int64_t start = 0, length = 0;

            float at (std::int64_t sample) const noexcept;
        };

        // Note d'une piste : sa part, les p-locks en vigueur et les réglages pris par les scènes.
        struct TrackScenes
        {
            bool hasNote = false;
            int bank = 0, part = 0;
            model::ParamMask stepLocked, applied;
            std::array<float, model::kNumTrackParams> stepValue {}, appliedValue {};
        };

        void prepareScenes() noexcept;
        void beginSceneBlock() noexcept;
        void noteScenes (const seq::TrigEvent& event) noexcept;
        void lockScenes (const seq::TrigEvent& event) noexcept;

        // Slide (SamplerSlide.cpp) : au plus kMaxSlides réglages glissent par piste.
        static constexpr int kMaxSlides = 16;

        struct Slide
        {
            struct Item
            {
                model::ParamId id {};
                float from = 0.0f, to = 0.0f;
            };

            std::array<Item, kMaxSlides> items {};
            int count = 0;
            std::int64_t start = 0, length = 1;
        };

        void startSlide (const seq::TrigEvent& event) noexcept;
        bool anySlide() const noexcept;
        void applySlides (std::int64_t sample) noexcept;
        void updateScenes (std::int64_t sample) noexcept;
        void updateTrackScenes (int track, float position, std::int64_t sample) noexcept;

        // Entrées (SamplerInput.cpp) : volume des paires, écoute directe vers le mix principal.
        void prepareInput() noexcept;
        void applyInput (const AudioBlockView& output) noexcept;

        // Machines sans sample (SamplerLive.cpp).
        void prepareLive() noexcept;
        live::LoopClock loopClock (std::int64_t sample, bool relocated) const noexcept;
        void beginLiveBlock (const Transport& transport) noexcept;
        void configureMachines() noexcept;
        void changePattern (int patternId) noexcept;
        void updateLive (std::int64_t sample) noexcept;
        void updateLiveTrack (int track, std::int64_t sample) noexcept;
        void applyLiveSound (int track, const model::TrackSound& sound, const model::Step& step, std::int64_t sample,
                             bool startEnvelope) noexcept;
        void triggerLive (const seq::TrigEvent& event) noexcept;
        void storeLocks (const seq::TrigEvent& event) noexcept;
        void lockLive (const seq::TrigEvent& event) noexcept;

        // Machine MIDI (SamplerMidiMachine.cpp) : trigs envoyes en MIDI, arpegiateur, CC, LFO.
        void prepareMidiMachine() noexcept;
        void triggerMidi (const seq::TrigEvent& event) noexcept;
        void lockMidi (const seq::TrigEvent& event) noexcept;
        void configureMidi (const model::Part& part, int bank, int partIndex, std::int64_t sample) noexcept;
        void updateMidiControls (std::int64_t sample) noexcept;
        void stopMidiMachine() noexcept;

        // Recorders (SamplerRecord.cpp).
        void prepareRecorders();
        void beginRecorderBlock (const Transport& transport) noexcept;
        void takeRecorderCommands() noexcept;
        void triggerRecorder (const seq::TrigEvent& event) noexcept;
        // Écrit les enregistrements du morceau qui commence en start ; renvoie sa longueur (1 quand
        // une note lit un tampon en cours d'écriture : rendu indépendant de la taille des blocs).
        int runRecorders (int start, int numSamples) noexcept;
        void runInternalRecorders (int start, int numSamples) noexcept;
        void captureSource (int source, const float* left, const float* right, int numSamples) noexcept; // 0 : mix

        rt::SnapshotExchange<model::Project>& projects;
        sample::SampleManager& samples;
        seq::Sequencer sequencer;
        seq::MidiEventBuffer midi;
        mix::Mixer mixer;
        std::atomic<std::uint32_t> activeOutputs { 0 };
        std::atomic<bool> fill { false };
        // One-shots : un mot par ensemble, pistes de lecture en bits 0.., d'enregistrement en bits 32...
        std::atomic<std::uint64_t> oneShotArm { 0 };
        std::atomic<std::uint64_t> oneShotDisarm { 0 };
        std::atomic<std::uint64_t> oneShotSpent { 0 };
        std::atomic<std::uint32_t> freeze { 0 };
        std::atomic<int> freezeLoop { 0 };
        std::atomic<int> freezeRateDivisor { 0 };
        std::atomic<std::uint32_t> soundingMask { 0 };
        std::array<std::atomic<std::uint64_t>, kNumTracks> playheads {}; // voice::Playhead::pack
        std::atomic<float> crossfader { 0.0f };
        CrossfadeRamp crossfade;
        bool crossfadeSnaps = true;  // premier bloc après prepare : sans rampe
        bool scenesPending = false;  // à recalculer au prochain point de la grille
        const model::Project* sceneProject = nullptr; // dernier projet vu (détecte un changement)
        std::array<TrackScenes, kNumTracks> scenes {};
        Listener listener { *this };
        double sampleRate = 48000.0;
        int noteCount = 0;

        const sample::SampleSlotTable* slots = nullptr; // valable pendant process()
        const model::Project* project = nullptr;        // valable pendant process()
        double tempo = model::kDefaultTempo;            // tempo du bloc (Transport)
        std::array<voice::TrackVoice, kNumTracks> voices {};
        std::array<fx::TrackFx, kNumTracks> effects {};

        rt::SpscFifo<PlayRequest> plays { 64 };
        rt::SpscFifo<KeyboardNote> keyboardNotes { 64 };
        std::atomic<std::uint32_t> keyboard { 0 }; // KeyboardSetup sur un mot, 0 : coupé
        std::array<int, kNumTracks> keyHeld {};    // note du clavier en cours, comme midiHeld
        model::Step playStep;           // trig fabriqué d'une note jouée (locks réservés par preparePlay)
        std::uint32_t heldKeys = 0;     // pistes dont la note vient d'une touche encore enfoncée
        std::array<std::int64_t, kNumTracks> heldGate {}; // durée de Gate de cette note
        std::int64_t playedNotes = 0;
        seq::MidiEventBuffer incomingMidi;
        std::size_t incomingRead = 0;
        std::array<DeferredStart, kNumTracks> deferred {};
        bool startingDeferred = false;
        std::array<PadRetrig, kNumTracks> retrigs {};
        bool repeatingPad = false; // startPlayed appelé par une reprise
        double playQuarter = 24000.0; // échantillons par noire, pour les reprises
        std::array<int, kNumTracks> midiHeld {}; // note reçue en cours : (canal - 1) * 128 + note, -1 : aucune
        double playedExtraPitch = 0.0;  // demi-tons d'une note jouée au-delà des bornes de Pitch

        std::atomic<int> recordRequest { -1 };
        rt::SpscFifo<RecordedNote> recordedNotes { 128 };
        int recordTrack = -1;        // piste armée, pour le bloc
        int recordPads = -1;         // KeyboardAction du mode de jeu à l'écran, -1 : aucun
        bool recordRunning = false;  // transport en lecture
        double recordPpq = 0.0;      // position du début du bloc
        double recordQuarter = 24000.0; // échantillons par noire
        HeldRecord heldRecord;
        std::array<PlayedTick, kNumTracks> playedTicks {};

        live::LiveRack rack;
        live::RecorderRack recorders;
        std::array<const float*, kNumInputChannels> pendingInput {}; // A, B, C, D du bloc (avant volume)
        int pendingInputSamples = 0;
        std::vector<float> inputScaled; // kNumInputChannels * maxBlockSize : entrées après volume
        std::array<mix::GainRamp, kNumInputPairs> directRamps {};
        double maxRecordSeconds = live::kMaxLoopSeconds;
        int livePattern = -1;          // pattern dont les machines sont en vigueur
        std::uint32_t liveMask = 0;    // pistes à machine sans sample
        std::uint32_t chainedMask = 0; // pistes Neighbor qui prennent la précédente
        midi::MidiMachine midiMachine;
        std::uint32_t midiMask = 0;    // pistes en machine MIDI
        std::uint32_t seqNoteOn = 0;   // pistes dont le séquenceur a envoyé une note MIDI (sa fin lui revient)
        model::Step noLocks;           // pas sans p-lock : valeurs de la part seules
        bool machinesSnap = true;      // premier bloc après prepare : sans rampe
        bool machinesDirty = false;    // projet changé : relire les machines
        bool liveRelocated = false;    // départ, saut, arrêt ou premier bloc (avant le séquenceur)
        std::array<int, kNumTracks> liveTrigPattern {}; // pattern du dernier trig appliqué
        std::array<bool, kNumTracks> liveContinuous {}; // aucun trig Sample dans le pattern

        // LFO : réglages et phases par piste ; modulation envoyée à la voix et au filtre (remise à
        // zéro une fois quand les LFO de la piste s'éteignent).
        std::array<mod::TrackLfos, kNumTracks> lfos {};
        std::array<bool, kNumTracks> modulated {};
        std::array<Slide, kNumTracks> slides {};
        std::int64_t sampleClock = 0; // échantillons depuis prepare
        std::int64_t blockClock = 0;  // premier échantillon du bloc
        bool ppqMoving = false;       // position musicale : ancre (échantillon, noires) tant que rien ne saute
        std::int64_t anchorSample = 0;
        double anchorPpq = 0.0;
        double samplesPerQuarter = 24000.0;
        double lfoBpm = 0.0;
        std::vector<float> scratch; // kChannelsPerBus * maxBlockSize
        std::vector<float> capture; // sources internes des recorders : 2 * (kNumTracks + 1) * maxBlockSize
        int scratchFrames = 0;
    };
}
