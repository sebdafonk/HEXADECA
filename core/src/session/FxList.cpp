#include <decatrack/core/session/FxMapping.h>
#include <decatrack/core/fx/FxKnobs.h>

// Listes d'effets de FX1 et FX2 (FILTER et EQ compris dans FX1) et valeurs par défaut.
namespace decatrack::session
{
    static_assert (static_cast<int> (model::paramInfo (model::ParamId::Fx1Type).maxValue) == fx::kNumFxTypes - 1);
    static_assert (static_cast<int> (model::paramInfo (model::ParamId::Fx2Type).maxValue) == fx::kNumFxTypes - 1);

    namespace
    {
        constexpr int typeValue (fx::FxType type) { return static_cast<int> (type); }

        constexpr FxListEntry kFx1List[] = {
            { typeValue (fx::FxType::Off) }, { kFx1Filter }, { kFx1Eq }, { typeValue (fx::FxType::DjEq) },
            { typeValue (fx::FxType::Phaser) }, { typeValue (fx::FxType::Flanger) }, { typeValue (fx::FxType::Chorus) },
            { typeValue (fx::FxType::Spatial) }, { typeValue (fx::FxType::Comb) }, { typeValue (fx::FxType::Comp) },
            { typeValue (fx::FxType::Lofi) }, { typeValue (fx::FxType::Delay) }, { typeValue (fx::FxType::Reverb) },
            { -1, "SPRING" }, { -1, "DARK" },
        };

        constexpr FxListEntry kFx2List[] = {
            { typeValue (fx::FxType::Off) }, { -1, "FILTER" }, { -1, "EQ" }, { typeValue (fx::FxType::DjEq) },
            { typeValue (fx::FxType::Phaser) }, { typeValue (fx::FxType::Flanger) }, { typeValue (fx::FxType::Chorus) },
            { typeValue (fx::FxType::Spatial) }, { typeValue (fx::FxType::Comb) }, { typeValue (fx::FxType::Comp) },
            { typeValue (fx::FxType::Lofi) }, { typeValue (fx::FxType::Delay) }, { typeValue (fx::FxType::Reverb) },
            { -1, "SPRING" }, { -1, "DARK" },
        };
    }

    std::span<const FxListEntry> fxList (int slot) noexcept
    {
        return slot == 0 ? std::span<const FxListEntry> (kFx1List) : std::span<const FxListEntry> (kFx2List);
    }

    int fxChoiceCount (int slot) noexcept
    {
        int count = 0;

        for (const auto& entry : fxList (slot))
            count += entry.value >= 0 ? 1 : 0;

        return count;
    }

    int fxChoiceAt (int slot, int position) noexcept
    {
        for (const auto& entry : fxList (slot))
            if (entry.value >= 0 && position-- == 0)
                return entry.value;

        return 0;
    }

    int fxChoicePosition (int slot, int value) noexcept
    {
        int position = 0;

        for (const auto& entry : fxList (slot))
        {
            if (entry.value == value)
                return position;

            position += entry.value >= 0 ? 1 : 0;
        }

        return 0;
    }

    namespace
    {
        constexpr model::ParamId kEqGains[] = { model::ParamId::EqLowGain, model::ParamId::EqMidGain, model::ParamId::EqHighGain };
    }

    bool eqActive (const model::TrackSound& sound) noexcept
    {
        for (const auto id : kEqGains)
            if (sound.param (id) != 0.0f)
                return true;

        return false;
    }

    int fx1Choice (const model::TrackSound& sound) noexcept
    {
        const int value = static_cast<int> (sound.param (model::ParamId::Fx1Type) + 0.5f);

        if (value == kFx1Filter || value == kFx1Eq || fx::fxTypeFromValue (value) != fx::FxType::Off)
            return value;

        if (sound.param (model::ParamId::FilterType) >= 0.5f)
            return kFx1Filter;

        return eqActive (sound) ? kFx1Eq : 0;
    }

    void chooseFx1 (model::TrackSound& sound, int choice) noexcept
    {
        if (choice != kFx1Filter && choice != kFx1Eq && ! fx::isFxTypeValue (choice))
            return;

        if (choice != kFx1Filter)
            sound.setParam (model::ParamId::FilterType, 0.0f);
        else if (sound.param (model::ParamId::FilterType) < 0.5f)
            sound.setParam (model::ParamId::FilterType, static_cast<float> (static_cast<int> (fx::FilterType::LowPass)));

        if (choice != kFx1Eq)
            for (const auto id : kEqGains)
                sound.setParam (id, 0.0f);

        // FILTER et EQ : aucun effet de slot (réglages A..F remis comme pour Off), la valeur reste.
        setFxType (sound, 0, fx::isFxTypeValue (choice) ? static_cast<float> (choice) : 0.0f);
        sound.setParam (model::ParamId::Fx1Type, static_cast<float> (choice));
    }

    float fxParamDefault (const model::TrackSound& sound, model::ParamId id) noexcept
    {
        const int slot = model::fxSlotOf (id);
        const int knob = model::fxKnobOf (id);

        if (slot < 0 || knob < 0)
            return model::paramInfo (id).defaultValue;

        const auto type = fx::fxTypeFromValue (sound.param (model::fxTypeParam (slot)));
        return static_cast<float> (fx::fxKnobInfo (type, knob).defaultValue);
    }
}
