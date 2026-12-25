#pragma once

#include "AdsrEnvelope.h"
#include "Playhead.h"
#include "GrainStretch.h"
#include "VoiceMath.h"
#include "../sample/SampleManager.h"

#include <cstdint>
#include <vector>

namespace decatrack::voice
{
    enum class SourceKind
    {
        Flex,   // sample en RAM (slot Flex)
        Static, // sample lu en streaming (slot Static, via le StaticStream de la voix)
    };

    // Bornes de NoteParams::rate (Rate x tempo / BPM du sample).
    inline constexpr double kMinRate = 1.0 / 16.0;
    inline constexpr double kMaxRate = 8.0;

    // Réglages d'une note, déjà résolus (part + p-locks) par l'appelant.
    struct NoteParams
    {
        double pitch = 0.0;   // demi-tons
        double start = 0.0;   // 0..1, fraction du sample
        double length = 1.0;  // 0..1, fraction du sample (la zone s'arrête à la fin du sample)
        float volume = 1.0f;  // gain linéaire
        float pan = 0.0f;     // -1..+1, puissance constante
        double attackMs = 0.0;
        double decayMs = 0.0;
        double sustain = 1.0;
        double releaseMs = 10.0;
        bool loop = false;    // boucle avant sur la zone
        std::int64_t gateSamples = -1; // release après ce nombre d'échantillons ; < 0 : jamais

        // Slices (module 2.3) : slice >= 0 joue la slice slice sur sliceCount (bornes entières, voir
        // model::sliceFrames) ; start et length s'appliquent alors à l'intérieur de la slice.
        int sliceCount = 0;
        int slice = -1;
        int sliceSpan = 1; // slices de la grille jouées à la suite (module 2b)

        // Slice libre (fractions du sample), à la place de la grille si sliceEnd > 0 ; son gain, sa
        // lecture à l'envers et son point de boucle (< 0 : le début).
        float sliceStart = 0.0f, sliceEnd = 0.0f, sliceLoop = -1.0f, sliceGain = 1.0f;
        bool reverse = false;

        // Vitesse (module 2.3). Sans stretch : multiplie la vitesse de lecture (durée et hauteur).
        // Avec stretch : la note avance à rate (durée), la hauteur ne dépend que de pitch x pitchRate.
        // rate <= 0 : la note ne part pas (RATE à 0). rateReverse : lecture à l'envers.
        // rateIsPitch : RATE agit sur pitchRate (modulation par les LFO), sinon sur rate.
        double rate = 1.0;
        double pitchRate = 1.0;
        bool rateReverse = false;
        bool rateIsPitch = false;
        bool stretch = false;
        bool beat = false; // time-stretch à grains courts (rythmique)

        // Attributs du sample (éditeur de sample). Gain linéaire du sample ; zone jouée (fractions du
        // sample) quand aucune slice n'est demandée ; point de boucle de cette zone (< 0 : son début) ;
        // boucle aller-retour (sinon boucle avant).
        float sampleGain = 1.0f;
        double trimStart = 0.0, trimEnd = 1.0;
        float loopPoint = -1.0f;
        bool pingPong = false;
    };

    // Réglages qu'un trig Lock (sans note) change sur une note en cours ; les autres (zone, boucle,
    // enveloppe, Gate) ne comptent qu'au départ de la note.
    struct LiveParams
    {
        double pitch = 0.0;  // demi-tons : vitesse de lecture changée tout de suite
        float volume = 1.0f; // gain et pan : rampe linéaire de kDeclickSeconds (pas de clic)
        float pan = 0.0f;
    };

    // Modulation d'une note par les LFO de la piste (module 2.5), ajoutée aux LiveParams : pitch en
    // demi-tons, volume et pan en unités du paramètre. Le résultat est borné : pitch à
    // +-kMaxModulatedPitch, volume à 0..1, pan à -1..+1.
    struct VoiceModulation
    {
        double pitch = 0.0;
        float volume = 0.0f;
        float pan = 0.0f;
    };

    inline constexpr double kMaxModulatedPitch = 24.0;

    // Une voix de lecture de sample.
    //
    // Lecture : position = trame entière + fraction, avancée à chaque échantillon de
    //   (fréquence du sample / fréquence de l'hôte) * 2^(pitch / 12), interpolation d'Hermite.
    // Zone : [start, start + length) du sample, en trames. La lecture la parcourt dans un index
    //   « virtuel » v = 0, 1, 2... déroulé à travers les boucles (sample::PlayRegion) ; v < 0, et v
    //   après la zone sans boucle, valent 0. Flex et Static lisent exactement les mêmes trames.
    //   Avec un point de boucle : du début à la fin, puis du point à la fin ; à l'envers, de la fin
    //   au point de boucle, puis de nouveau de la fin à ce point.
    // Static : la voix tire les trames de son StaticStream (qui déroule lui-même la zone) dans un
    //   petit anneau.
    // Anti-clic : fondu de kDeclickSeconds à la fin de la zone (sans boucle) et sur fadeOut().
    // Time-stretch (NoteParams::stretch) : la position de la note avance de step = fichier / hôte x
    //   rate, et deux grains (GrainStretch) la relisent à fichier / hôte x 2^(pitch / 12).
    //
    // Thread audio : start, render, release, fadeOut, stop sont noexcept et sans allocation.
    // Le sample est relu par numéro de slot dans le tableau passé à chaque appel (voir SampleManager).
    class SampleVoice
    {
    public:
        // Hors du thread audio. stream : flux Static de cette voix (nullptr : Static muet).
        void prepare (double hostSampleRate, sample::StaticStream* stream);

        // Recorders lus par les slots Flex kNumFlexSlots + piste (module 2.9) : kNumTracks tampons,
        // relus à chaque appel. nullptr : ces slots sont vides.
        void setRecorders (const sample::LiveBuffer* buffers) noexcept { recorders = buffers; }

        // Piste dont la note en cours lit le recorder, ou -1.
        int recorderTrack() const noexcept { return active && kind == SourceKind::Flex ? recorderOfSlot (slot) : -1; }

        // Démarre une note au premier échantillon du prochain render(). false si le slot est vide
        // ou la zone nulle (la voix reste alors arrêtée).
        bool start (const sample::SampleSlotTable& slots, SourceKind kind, int slot, const NoteParams& params) noexcept;

        // Ajoute numSamples échantillons de la voix à left / right.
        void render (const sample::SampleSlotTable& slots, float* left, float* right, int numSamples) noexcept;

        // Applique les p-locks d'un trig Lock à la note en cours (sans effet si la voix est arrêtée).
        void applyLive (const LiveParams& params) noexcept;

        // Modulation des LFO (sans effet si la voix est arrêtée ; remise à zéro par start). Pitch
        // change tout de suite ; volume et pan suivent une rampe linéaire de rampSamples
        // échantillons (0 : tout de suite). Sans appel, la note sonne exactement comme avant le 2.5.
        void setModulation (const VoiceModulation& modulation, std::int64_t rampSamples) noexcept;

        // Change le Gate de la note en cours (échantillons depuis son départ ; < 0 : tenue). Déjà
        // dépassé : release tout de suite.
        void setGate (std::int64_t samples) noexcept { gate = samples < 0 ? -1 : (samples > elapsed ? samples : elapsed); }

        void release() noexcept;  // lance la release de l'enveloppe
        void fadeOut() noexcept;  // s'éteint en kDeclickSeconds (coupure par un nouveau trig)
        void stop() noexcept;     // arrêt immédiat

        bool isActive() const noexcept { return active; }
        Playhead playhead() const noexcept; // position et sens dans le fichier (inactive : voix arrêtée)
        bool isFadingOut() const noexcept { return fadeRemaining >= 0; }
        std::int64_t samplesSinceStart() const noexcept { return elapsed; }
        std::int64_t zoneFrames() const noexcept { return zone.length; }
        double increment() const noexcept { return step; }          // trames par échantillon (durée)
        double pitchIncrement() const noexcept { return stretching ? pitchStep : step; }
        bool isStretching() const noexcept { return stretching; }
        std::int64_t zoneFirstFrame() const noexcept { return zone.first; }
        const LiveParams& liveParams() const noexcept { return live; } // réglages visés de la note
        float currentVolume() const noexcept { return volume; }
        PanGains currentPan() const noexcept { return pan; }
        const AdsrEnvelope& envelope() const noexcept { return adsr; }

    private:
        template <typename FrameReader>
        void renderWith (FrameReader& reader, float* left, float* right, int numSamples) noexcept;
        template <typename FrameReader>
        void renderStretched (FrameReader& reader, float* left, float* right, int numSamples) noexcept;
        template <typename FrameReader>
        double alignedGrainStart (FrameReader& reader, double ideal) noexcept;
        bool applyGain (float l, float r, float* left, float* right, int i) noexcept; // false : note finie
        void updateSteps (double pitch) noexcept;
        void applyTargets (std::int64_t rampSamples) noexcept; // live + modulation -> pitch, rampes

        void fillRing (std::int64_t lastNeeded) noexcept;
        float ringFrame (int channel, std::int64_t v) const noexcept;

        friend struct FlexReader;
        friend struct StaticReader;

        void stepRamp() noexcept;

        double hostRate = 48000.0;
        sample::StaticStream* stream = nullptr;
        const sample::LiveBuffer* recorders = nullptr;
        std::int64_t declickSamples = 1;

        // Note en cours.
        bool active = false;
        SourceKind kind = SourceKind::Flex;
        int slot = -1;
        std::int64_t sourceFrames = 0; // longueur du sample joué
        sample::PlayRegion zone;       // zone lue, sens et boucle
        float sliceGain = 1.0f;
        std::int64_t index = 0;   // trame virtuelle courante
        double fraction = 0.0;    // 0..1
        double step = 1.0;        // trames par échantillon
        double endFadeFrames = 1.0;
        PanGains pan;
        float volume = 1.0f;
        LiveParams live;
        VoiceModulation modulation;
        bool modulated = false;
        double fileToHost = 1.0;  // fréquence du sample / fréquence de l'hôte
        double rate = 1.0;        // NoteParams::rate
        double pitchRate = 1.0;   // NoteParams::pitchRate (avec stretch)
        bool stretching = false;  // time-stretch
        double pitchStep = 1.0;   // trames par échantillon lues par les grains
        GrainStretch grains;

        // Rampe de volume et de pan (trig Lock) : échantillons restants, pas, cibles exactes.
        std::int64_t rampRemaining = 0;
        float volumeDelta = 0.0f, leftDelta = 0.0f, rightDelta = 0.0f;
        float volumeTarget = 1.0f;
        PanGains panTarget;

        AdsrEnvelope adsr;
        std::int64_t elapsed = 0;
        std::int64_t gate = -1;
        std::int64_t fadeRemaining = -1; // >= 0 : fondu de sortie en cours

        // Anneau Static : trames virtuelles [ringEnd - kRingFrames, ringEnd).
        static constexpr int kRingFrames = 16384; // puissance de 2 (les grains relisent en arrière)
        static constexpr int kRingChunk = 256;   // trames lues par appel au flux
        std::vector<float> ring;                 // kMaxSampleChannels * kRingFrames
        std::int64_t ringEnd = 0;
    };
}
