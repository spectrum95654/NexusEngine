#include "nexus/core/platform.hpp"
#include <stdexcept>

namespace nexus {
SYSTEM_POWER_STATUS power_status() {
    SYSTEM_POWER_STATUS p{};
    if (!GetSystemPowerStatus(&p))
        throw std::runtime_error("GetSystemPowerStatus failed");
    return p;
}

}
