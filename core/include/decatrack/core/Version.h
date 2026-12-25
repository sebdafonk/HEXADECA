#pragma once

#include <string_view>

namespace decatrack
{
    // Version du projet (issue de project() dans le CMakeLists racine).
    std::string_view versionString() noexcept;
}
