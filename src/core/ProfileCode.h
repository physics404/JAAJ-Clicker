#pragma once
#include <optional>
#include <string>

#include "core/Profiles.h"

namespace profilecode {
    std::string                      Encode(const profiles::Profile& profile);
    std::optional<profiles::Profile> Decode(const std::string& code);
}
