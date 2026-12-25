#pragma once

#include <array>

namespace decatrack::control
{
    // Longueurs de boucle du freeze choisies aux touches de pas 1 à 8, en 1/64 de noire (64 = une
    // noire), dans deux échelles : 1:2 (binaire) et 1:3 (ternaire et pointée).
    inline constexpr int kNumFreezeScales = 2;
    inline constexpr int kNumFreezeTimes = 8;
    inline constexpr double kFreezeUnitQuarters = 1.0 / 64.0;
    inline constexpr std::array<std::array<int, kNumFreezeTimes>, kNumFreezeScales> kFreezeTimes { {
        { 1, 2, 4, 8, 16, 32, 64, 128 },
        { 1, 3, 6, 12, 24, 48, 96, 128 },
    } };
}
