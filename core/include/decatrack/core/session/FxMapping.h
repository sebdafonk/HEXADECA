#pragma once

#include "../fx/FxSettings.h"
#include "../model/Part.h"

#include <span>
#include <string>

namespace decatrack::session
{
    // Pages FX1 et FX2 (module 2.6) : le sens des encodeurs A..F dépend du type d'effet du slot.
    // Thread message seulement (std::string).

    // Nom court du réglage knob (0..kFxKnobs-1) pour ce type : "TIME", "DCAY"... ; "-" s'il ne sert pas.
    const char* fxKnobName (fx::FxType type, int knob) noexcept;
    bool fxKnobUsed (fx::FxType type, int knob) noexcept;

    // Valeur lisible du réglage knob du slot (le temps du delay dépend de SYNC) : "1/8D", "350ms",
    // "2.0s", "4.5:1", "12 bit", "+6.0dB", "90deg", "-" (réglage sans effet)...
    std::string formatFxKnob (const fx::FxSlotSettings& slot, int knob);

    // Réglages du slot d'une part (type et A..F, sans p-lock).
    fx::FxSlotSettings partFxSlot (const model::TrackSound& sound, int slot) noexcept;

    // Change le type du slot dans la part et remet ses réglages A..F aux valeurs par défaut du
    // nouveau type (fx::fxDefaultKnobs) ; rien si le type ne change pas.
    void setFxType (model::TrackSound& sound, int slot, float typeValue) noexcept;

    // Liste de FX1 (2026-12-16) : elle propose aussi le filtre et l'EQ. Ce sont deux valeurs de Fx1Type
    // sans effet de slot (le moteur les traite comme Off) ; FX1 ne fait qu'une chose à la fois.
    inline constexpr int kFx1Filter = fx::kFxFilterValue; // 9
    inline constexpr int kFx1Eq = fx::kFxEqValue;         // 10

    // Listes FX1 et FX2 dans l'ordre du manuel de la machine d'origine (2026-12-16), DLY et REV à la
    // fin. Les effets qu'elle a et pas DecaTrack y sont grisés, en attendant.
    struct FxListEntry
    {
        int value = -1;                // valeur de Fx1Type / Fx2Type ; -1 : effet pas encore là
        const char* missing = nullptr; // son nom
    };

    std::span<const FxListEntry> fxList (int slot) noexcept;

    // L'encodeur TYPE parcourt les effets présents, dans l'ordre de la liste.
    int fxChoiceCount (int slot) noexcept;
    int fxChoiceAt (int slot, int position) noexcept;
    int fxChoicePosition (int slot, int value) noexcept;

    // Ce que montre FX1 : un fx::FxType, kFx1Filter ou kFx1Eq. Un son sans choix enregistré (ancien
    // projet) dont le filtre ou l'EQ agit les montre.
    int fx1Choice (const model::TrackSound& sound) noexcept;
    bool eqActive (const model::TrackSound& sound) noexcept; // un gain d'EQ non nul

    // Choix dans la liste de FX1 : coupe le filtre et l'EQ qui ne sont pas choisis ; FILTER passe un
    // filtre coupé en passe-bas.
    void chooseFx1 (model::TrackSound& sound, int choice) noexcept;

    // Valeur par défaut d'un paramètre d'effet pour la part : celle du type du slot pour A..F.
    float fxParamDefault (const model::TrackSound& sound, model::ParamId id) noexcept;
}
