#pragma once
#include <optional>

// AC/battery transitions. Portable model; the host feeds it from the shared
// power notifications, so no second monitor or registration exists.
namespace nexus::power {
struct PowerSourceEvent {
    bool connected;
    int percent;
};

class PowerSourceTracker {
    int last_ = -1; // unknown

public:
    // ac_line: 0 battery, 1 AC, anything else unknown. percent > 100 is unknown.
    // The first valid observation only sets the baseline.
    constexpr std::optional<PowerSourceEvent> observe(unsigned ac_line, unsigned percent) noexcept {
        if (ac_line > 1u)
            return std::nullopt;
        const bool changed = last_ >= 0 && last_ != static_cast<int>(ac_line);
        last_ = static_cast<int>(ac_line);
        if (!changed || percent > 100u)
            return std::nullopt;
        return PowerSourceEvent{ac_line == 1u, static_cast<int>(percent)};
    }
};
}

#ifdef _WIN32
#include <windows.h>

namespace nexus::power {
inline std::optional<SYSTEM_POWER_STATUS> battery_status() noexcept {
    SYSTEM_POWER_STATUS status{};
    if (!GetSystemPowerStatus(&status))
        return std::nullopt;
    return status;
}
inline std::optional<PowerSourceEvent> poll(PowerSourceTracker &tracker) noexcept {
    auto status=battery_status();
    if(!status) return std::nullopt;
    return tracker.observe(status->ACLineStatus, status->BatteryLifePercent);
}
}
#endif
