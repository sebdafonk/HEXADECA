#pragma once

#include <cstdint>

namespace decatrack::model
{
    // Réglages du mixeur (module 1.4), rangés dans le Project : comme la table de mixage d'un DAW,
    // ils ne changent pas avec le pattern ni la part. Ils s'ajoutent au son de la note (Volume et Pan
    // de la part, p-lockables) sans le remplacer : le Volume reste la vélocité MIDI, le mixeur n'agit
    // que sur l'audio.

    // Où va une piste. Valeurs écrites dans les fichiers : ne pas renuméroter.
    enum class TrackRouting : std::uint8_t
    {
        Auto = 0,     // sortie séparée activée par l'hôte : la piste y va seule ; sinon mix + sortie
        Main = 1,     // mix principal seulement
        Separate = 2, // sortie séparée seulement
        Both = 3,     // mix principal et sortie séparée
    };

    inline constexpr int kNumTrackRoutings = 4;

    // Prise de la sortie séparée. Valeurs écrites dans les fichiers : ne pas renuméroter.
    enum class SeparateTap : std::uint8_t
    {
        PostFader = 0, // après niveau et balance
        PreFader = 1,  // avant niveau et balance (mute et solo s'appliquent quand même)
    };

    inline constexpr int kNumSeparateTaps = 2;

    // Niveau d'une tranche ou du master, en dB. kMixLevelMinDb et en dessous : silence (-inf).
    inline constexpr float kMixLevelMinDb = -70.0f;
    inline constexpr float kMixLevelMaxDb = 6.0f;

    constexpr float clampMixLevel (float db) noexcept
    {
        if (! (db >= kMixLevelMinDb)) // attrape aussi NaN
            return kMixLevelMinDb;

        return db > kMixLevelMaxDb ? kMixLevelMaxDb : db;
    }

    // Balance -1 (gauche) .. +1 (droite). NaN : centre.
    constexpr float clampBalance (float balance) noexcept
    {
        if (! (balance == balance))
            return 0.0f;

        return balance < -1.0f ? -1.0f : (balance > 1.0f ? 1.0f : balance);
    }

    // Tranche de mixeur d'une piste.
    struct TrackMix
    {
        float levelDb = 0.0f; // kMixLevelMinDb (silence) .. kMixLevelMaxDb
        float balance = 0.0f; // au centre : gain 1 des deux côtés
        bool mute = false;
        bool solo = false;
        bool cue = false; // la piste est envoyée à la sortie Cue (pré-écoute)
        TrackRouting routing = TrackRouting::Auto;
        SeparateTap tap = SeparateTap::PostFader;

        void setLevelDb (float db) noexcept { levelDb = clampMixLevel (db); }
        void setBalance (float value) noexcept { balance = clampBalance (value); }

        bool operator== (const TrackMix&) const = default;
    };
}
