#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

namespace decatrack::control
{
    // Raccourcis clavier des touches de pas, disposition AZERTY : la rangée A..I pour les pas 1 à 8,
    // la rangée Q..K pour les pas 9 à 16. Logique pure (thread de l'interface) : quelle touche vise
    // quel pas, et lesquelles sont tenues (la répétition automatique est ignorée).
    inline constexpr std::string_view kStepShortcutKeys = "AZERTYUIQSDFGHJK";
    inline constexpr int kNumStepShortcuts = static_cast<int> (kStepShortcutKeys.size());

    // Pas visé (0..15) par un code de touche (caractère de la disposition en cours, casse libre).
    constexpr std::optional<int> stepOfKey (int keyCode) noexcept
    {
        const int upper = keyCode >= 'a' && keyCode <= 'z' ? keyCode - 'a' + 'A' : keyCode;

        for (int step = 0; step < kNumStepShortcuts; ++step)
            if (upper == kStepShortcutKeys[static_cast<std::size_t> (step)])
                return step;

        return std::nullopt;
    }

    class HeldStepKeys
    {
    public:
        // false si la touche était déjà tenue : répétition du clavier, à ignorer.
        bool press (int step) noexcept
        {
            if (! isStep (step) || held (step))
                return false;

            bits |= bit (step);
            return true;
        }

        bool held (int step) const noexcept { return isStep (step) && (bits & bit (step)) != 0; }

        // Relâche les touches que isDown (caractère) ne voit plus enfoncées, et appelle released (pas).
        template <typename IsDown, typename Released>
        bool releaseUnless (IsDown&& isDown, Released&& released)
        {
            bool any = false;

            for (int step = 0; step < kNumStepShortcuts; ++step)
                if (held (step) && ! isDown (kStepShortcutKeys[static_cast<std::size_t> (step)]))
                {
                    bits &= ~bit (step);
                    released (step);
                    any = true;
                }

            return any;
        }

    private:
        static constexpr bool isStep (int step) noexcept { return step >= 0 && step < kNumStepShortcuts; }
        static constexpr std::uint32_t bit (int step) noexcept { return std::uint32_t { 1 } << step; }

        std::uint32_t bits = 0;
    };

    // Sous REC, une lettre tenue désigne le pas qu'elle visait à l'appui : avec Maj, les encodeurs le
    // verrouillent. Au relâchement, ce qui restait en suspens est rendu : le trig à retirer (lettre seule
    // sur un pas occupé) ou la bascule de l'enregistrement (Maj + R sans encodeur).
    class StepHolds
    {
    public:
        struct Release
        {
            int step = -1;          // pas de la lettre, -1 : la touche n'en tenait pas
            bool remove = false;    // retirer son trig
            bool toggleRec = false; // basculer l'enregistrement en jouant
        };

        // key : 0 .. 15 (la lettre) ; step : 0 .. 63.
        void press (int key, int step, bool removeOnRelease = false, bool togglesRec = false) noexcept
        {
            if (key >= 0 && key < kNumStepShortcuts && step >= 0 && step < 64)
                keys[static_cast<std::size_t> (key)] = { step, removeOnRelease, togglesRec };
        }

        // Les pas tenus (bit = pas), 0 : aucun.
        std::uint64_t steps() const noexcept
        {
            std::uint64_t mask = 0;

            for (const auto& key : keys)
                if (key.step >= 0)
                    mask |= std::uint64_t { 1 } << key.step;

            return mask;
        }

        void keepTrigs() noexcept // Maj est là : les lettres tenues ne retirent plus leur trig
        {
            for (auto& key : keys)
                key.remove = false;
        }

        void markLocked() noexcept // un verrou a été écrit : plus rien en suspens
        {
            for (auto& key : keys)
                key.remove = key.toggleRec = false;
        }

        Release release (int key) noexcept
        {
            if (key < 0 || key >= kNumStepShortcuts)
                return {};

            const auto released = keys[static_cast<std::size_t> (key)];
            keys[static_cast<std::size_t> (key)] = {};
            return released;
        }

        void cancel() noexcept { keys = {}; } // focus perdu, autre piste : rien au relâchement

    private:
        std::array<Release, kNumStepShortcuts> keys {};
    };
}
