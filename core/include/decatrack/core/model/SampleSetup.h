#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace decatrack::model
{
    // Réglages d'un sample, rangés avec son slot (module 2.3) : découpage en slices et tempo
    // d'origine. Ils suivent le fichier : charger un autre fichier dans le slot les remet à zéro.

    inline constexpr int kMaxSlices = 64;
    inline constexpr float kMinSampleBpm = 30.0f;
    inline constexpr float kMaxSampleBpm = 300.0f;
    inline constexpr float kMaxSliceGain = 16.0f;       // +24 dB
    inline constexpr float kMinSliceFraction = 1.0e-5f; // longueur minimale d'une slice

    // Seuil de détection des transitoires (réglage TRES) : montée de niveau en dB ; 0 = off.
    inline constexpr float kMinTransientDb = 1.0f;
    inline constexpr float kMaxTransientDb = 24.0f;

    // 0 (off, NaN compris) ou borné à kMinTransientDb..kMaxTransientDb.
    inline float clampTransientDb (float db) noexcept
    {
        if (! (db > 0.0f))
            return 0.0f;

        return db < kMinTransientDb ? kMinTransientDb : (db > kMaxTransientDb ? kMaxTransientDb : db);
    }

    // Attributs du sample (éditeur de sample) : réglés par slot, comme le tempo d'origine.
    enum class LoopMode : std::uint8_t
    {
        Off = 0,      // ignore le point de boucle
        On = 1,       // boucle du point de boucle à la fin du trim
        PingPong = 2, // aller-retour entre le point de boucle et la fin
    };

    enum class StretchMode : std::uint8_t
    {
        Off = 0,
        Normal = 1, // granulaire, grains de kGrainSeconds
        Beat = 2,   // granulaire à grains courts, pour le matériel rythmique
    };

    inline constexpr float kMaxSampleGainDb = 24.0f;
    inline constexpr float kMinTrimFraction = 1.0e-5f;

    // Calage d'un déclenchement manuel (QUANTIZED TRIG) : 0 immédiat, 1 fin du pattern, puis un nombre de
    // pas (indices 2..).
    inline constexpr int kTrigQuantSteps[] = { 1, 2, 3, 4, 6, 8, 12, 16, 24, 32, 48, 64, 96, 128, 192, 256 };
    inline constexpr int kNumTrigQuants = 2 + static_cast<int> (sizeof (kTrigQuantSteps) / sizeof (kTrigQuantSteps[0]));
    inline constexpr int kTrigQuantDirect = 0, kTrigQuantPattern = 1;

    // Une slice libre : positions en fraction du sample. Les slices peuvent être de longueurs
    // différentes, se chevaucher et laisser des trous. Rien ne modifie le fichier.
    struct Slice
    {
        float start = 0.0f, end = 1.0f;
        float loop = -1.0f;   // point de boucle (start..end) ; < 0 : la boucle reprend au début
        bool reverse = false; // lue à l'envers
        float gain = 1.0f;    // normalisation

        bool operator== (const Slice&) const = default;
    };

    struct SampleSetup
    {
        // Nombre de slices : 0 = aucune. Sans points, 2..kMaxSlices slices de même longueur (grille
        // régulière) ; avec points, leur nombre (1..kMaxSlices).
        int slices = 0;

        // Tempo d'origine du sample en BPM ; 0 = inconnu. Avec le time-stretch (paramètre Stretch),
        // la vitesse de lecture suit tempo du projet / bpm.
        float bpm = 0.0f;

        // Slices libres, triées par début ; vide : grille régulière.
        std::vector<Slice> points {};

        // Seuil TRES (dB) avec lequel les slices libres ont été placées sur les transitoires ; 0 :
        // pas de détection (grille, slices à la main ou aucune). Les points sont gardés tels quels :
        // seul un nouveau réglage de TRES relance la détection.
        float transientDb = 0.0f;

        // Attributs : gain du sample (dB, au départ d'une note), modes de boucle et de stretch (le
        // paramètre de piste en AUTO les utilise), zone jouée (trim, en fractions du sample), point de
        // boucle (< 0 : le début du trim) et calage des déclenchements manuels.
        float gainDb = 0.0f;
        LoopMode loopMode = LoopMode::Off;
        StretchMode stretchMode = StretchMode::Off;
        float trimStart = 0.0f, trimEnd = 1.0f;
        float loopPoint = -1.0f;
        int trigQuant = kTrigQuantDirect;

        bool hasSlices() const noexcept { return slices >= 2 || ! points.empty(); }
        bool hasTrim() const noexcept { return trimStart > 0.0f || trimEnd < 1.0f; }
        bool attributesDefault() const noexcept
        {
            return gainDb == 0.0f && loopMode == LoopMode::Off && stretchMode == StretchMode::Off && ! hasTrim()
                   && loopPoint < 0.0f && trigQuant == kTrigQuantDirect;
        }

        bool isDefault() const noexcept
        {
            return slices == 0 && bpm == 0.0f && points.empty() && transientDb == 0.0f && attributesDefault();
        }
        bool operator== (const SampleSetup&) const = default;
    };

    // Aucun réglage. Construit au chargement : un vecteur vide alloue en Debug sous MSVC, et le
    // thread audio en a besoin.
    inline const SampleSetup kNoSampleSetup {};

    // Grille normalisée : slices < 2 -> 0, au-delà -> kMaxSlices ; bpm <= 0 ou NaN -> 0, sinon
    // borné à kMinSampleBpm..kMaxSampleBpm.
    inline SampleSetup makeSampleSetup (int slices, float bpm) noexcept
    {
        SampleSetup s;
        s.slices = slices < 2 ? 0 : (slices > kMaxSlices ? kMaxSlices : slices);

        if (bpm > 0.0f) // faux pour NaN
            s.bpm = bpm < kMinSampleBpm ? kMinSampleBpm : (bpm > kMaxSampleBpm ? kMaxSampleBpm : bpm);

        return s;
    }

    // Attributs de from recopiés dans to (le reste de to ne change pas).
    inline void copyAttributes (const SampleSetup& from, SampleSetup& to) noexcept
    {
        to.gainDb = from.gainDb;
        to.loopMode = from.loopMode;
        to.stretchMode = from.stretchMode;
        to.trimStart = from.trimStart;
        to.trimEnd = from.trimEnd;
        to.loopPoint = from.loopPoint;
        to.trigQuant = from.trigQuant;
    }

    // Attributs bornés : gain au demi-dB, trim dans le sample, point de boucle dans le trim.
    inline void normaliseAttributes (SampleSetup& s) noexcept
    {
        const auto unit = [] (float v) { return v >= 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f; }; // NaN : 0

        s.gainDb = s.gainDb == s.gainDb ? std::clamp (std::round (s.gainDb * 2.0f) * 0.5f, -kMaxSampleGainDb, kMaxSampleGainDb) : 0.0f;

        if (static_cast<int> (s.loopMode) < 0 || static_cast<int> (s.loopMode) > 2) s.loopMode = LoopMode::Off;
        if (static_cast<int> (s.stretchMode) < 0 || static_cast<int> (s.stretchMode) > 2) s.stretchMode = StretchMode::Off;

        s.trimStart = std::min (unit (s.trimStart), 1.0f - kMinTrimFraction);
        s.trimEnd = std::max (unit (s.trimEnd), s.trimStart + kMinTrimFraction);
        s.loopPoint = s.loopPoint > s.trimStart && s.loopPoint < s.trimEnd ? s.loopPoint : -1.0f;
        s.trigQuant = s.trigQuant >= 0 && s.trigQuant < kNumTrigQuants ? s.trigQuant : kTrigQuantDirect;
    }

    // Une slice bornée : début et fin dans le sample, longueur minimale, boucle dans la slice.
    inline Slice normaliseSlice (Slice s) noexcept
    {
        const auto unit = [] (float v) { return v >= 0.0f ? std::min (v, 1.0f) : 0.0f; }; // NaN : 0
        s.start = std::min (unit (s.start), 1.0f - kMinSliceFraction);
        s.end = std::max (unit (s.end), s.start + kMinSliceFraction);
        s.loop = s.loop > s.start && s.loop < s.end ? s.loop : -1.0f;
        s.gain = s.gain > 0.0f ? std::min (s.gain, kMaxSliceGain) : 1.0f;
        return s;
    }

    // Réglages normalisés, grille ou slices libres (bornées, triées, au plus kMaxSlices).
    inline SampleSetup normaliseSetup (const SampleSetup& setup)
    {
        auto result = makeSampleSetup (setup.slices, setup.bpm);
        result.transientDb = clampTransientDb (setup.transientDb);
        copyAttributes (setup, result);
        normaliseAttributes (result);

        if (setup.points.empty())
            return result;

        result.points = setup.points;

        for (auto& slice : result.points)
            slice = normaliseSlice (slice);

        std::stable_sort (result.points.begin(), result.points.end(),
                          [] (const Slice& a, const Slice& b) { return a.start < b.start; });

        if (result.points.size() > static_cast<std::size_t> (kMaxSlices))
            result.points.resize (kMaxSlices);

        result.slices = static_cast<int> (result.points.size());
        return result;
    }

    // Slice jouée (0..slices-1) pour la valeur du paramètre Slice (0 = off, 1..kMaxSlices), ou -1
    // si le sample n'a pas de slices ou si Slice est à 0. Une valeur au-delà du nombre de slices
    // reboucle : Slice 9 sur 8 slices joue la slice 1.
    inline int sliceIndex (const SampleSetup& setup, float sliceParam) noexcept
    {
        if (! setup.hasSlices() || ! (sliceParam >= 0.5f))
            return -1;

        const int number = static_cast<int> (sliceParam + 0.5f); // arrondi, sliceParam > 0
        return (number - 1) % setup.slices;
    }

    // Trames [first, first + length) de la slice index sur numFrames trames : bornes entières
    // index * numFrames / slices (les slices se touchent, sans trou ni recouvrement).
    struct FrameZone
    {
        std::int64_t first = 0;
        std::int64_t length = 0;
    };

    constexpr FrameZone sliceFrames (std::int64_t numFrames, int slices, int index) noexcept
    {
        if (slices < 1 || index < 0 || index >= slices || numFrames <= 0)
            return { 0, numFrames > 0 ? numFrames : 0 };

        const auto begin = numFrames * index / slices;
        const auto end = numFrames * (index + 1) / slices;
        return { begin, end - begin };
    }

    // Trame la plus proche d'une position (fraction du sample).
    inline std::int64_t frameOfFraction (std::int64_t numFrames, float fraction) noexcept
    {
        const auto frame = static_cast<std::int64_t> (static_cast<double> (fraction) * static_cast<double> (numFrames) + 0.5);
        return std::clamp<std::int64_t> (frame, 0, numFrames > 0 ? numFrames : 0);
    }
}
