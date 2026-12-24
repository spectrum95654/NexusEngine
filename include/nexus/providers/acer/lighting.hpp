#pragma once
#include "nexus/providers/acer/lighting_protocol.hpp"
#include <vector>

namespace nexus {
// Preflight all reports and capabilities before writing; no A4 readback.
enum class LedAvailability { RequireAll, SkipAbsent };
void set_lights(const std::vector<LedSettings> &, LedAvailability policy = LedAvailability::RequireAll);
}
