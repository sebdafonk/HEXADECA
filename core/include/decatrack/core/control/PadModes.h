#pragma once

#include <array>

namespace decatrack::control
{
    // Pads VELOCITIES et RETRIGS (et FREEZE pour la boucle du delay) : 16 vélocités de 8 à 127,
    // 16 vitesses de 1/1 à 1/80 de ronde.
    inline constexpr int kNumPadRates = 16;
    inline constexpr std::array<int, kNumPadRates> kPadRetrigRates { 1, 2, 3, 4, 5, 6, 8, 12, 16, 20, 24, 32, 40, 48, 64, 80 };

    constexpr int padVelocity (int key) noexcept { return key >= kNumPadRates - 1 ? 127 : (key + 1) * 8; }
}
