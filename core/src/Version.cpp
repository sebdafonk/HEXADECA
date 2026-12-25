#include "decatrack/core/Version.h"

namespace decatrack
{
    std::string_view versionString() noexcept
    {
        return DECATRACK_VERSION_STRING;
    }
}
