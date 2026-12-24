#pragma once
#include "nexus/providers/acer/config_protocol.hpp"
#include <cstdint>

namespace nexus {
// All five recognized profiles may request cooling; never change profile during a transaction.
inline constexpr bool fan_profile_stable(Profile initial, Profile current) noexcept {
    return static_cast<unsigned>(initial) <= static_cast<unsigned>(Profile::Eco) && initial == current;
}

struct FansState {
    uint16_t behavior;
    uint16_t cpu_percent;
    uint16_t gpu_percent;
};

FansState read_fans();
// One WMI session per transaction. Percentages are unknown outside manual mode (0xffff).
FansState configure_fans(uint16_t expected, unsigned manual_mask, bool maximum, unsigned cpu, unsigned gpu,
                         int channel);
}
